#include "editor/document.h"

#include <algorithm>
#include <cerrno>
#include <fstream>
#include <iterator>
#include <system_error>

#include "util/utf.h"

namespace fs = std::filesystem;

namespace {

std::u32string pathText(const fs::path& p) { return p.u32string(); }

std::u32string errText(const std::error_code& ec) { return utf::u32(ec.message()); }

}  // namespace

bool Document::load(const fs::path& p, std::u32string& error, bool& mixedEol) {
  std::error_code ec;
  const auto size = fs::file_size(p, ec);
  if (ec) {
    error = U"Can't read " + pathText(p) + U": " + errText(ec);
    return false;
  }
  if (size > (1ull << 30)) {
    error = pathText(p) + U" is over 1 GB, which is more than Edit can hold.";
    return false;
  }
  std::ifstream f(p, std::ios::binary);
  if (!f) {
    error = U"Can't open " + pathText(p) + U": " + errText(std::error_code(errno, std::generic_category()));
    return false;
  }
  std::string bytes(static_cast<std::size_t>(size), '\0');
  f.read(bytes.data(), static_cast<std::streamsize>(size));
  bytes.resize(static_cast<std::size_t>(f.gcount()));
  if (f.bad()) {
    error = U"Error while reading " + pathText(p);
    return false;
  }

  DecodedText d = decodeText(bytes);
  buf.setText(d.text);
  synValid = 0;
  encoding = d.encoding;
  eol = d.eol;
  mixedEol = d.mixedEol;
  path = p;
  resetHistory();
  return true;
}

bool Document::save(const fs::path& p, std::u32string& error, bool& fellBack) {
  const EncodedText e = encodeText(buf.allText(), encoding, eol);

  // Write beside the target, then swap it in, so a failed write never leaves
  // a half-written file where the good one was.
  fs::path tmp = p;
  tmp += L".edit-tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) {
      error = U"Can't write " + pathText(p) + U": " + errText(std::error_code(errno, std::generic_category()));
      return false;
    }
    f.write(e.bytes.data(), static_cast<std::streamsize>(e.bytes.size()));
    f.close();
    if (!f) {
      std::error_code ignore;
      fs::remove(tmp, ignore);
      error = U"Error while writing " + pathText(p) + U" (disk full?)";
      return false;
    }
  }
  std::error_code ec;
  fs::rename(tmp, p, ec);
  if (ec) {
    std::error_code ignore;
    fs::remove(tmp, ignore);
    error = U"Can't save " + pathText(p) + U": " + errText(ec);
    return false;
  }

  encoding = e.encoding;
  fellBack = e.fellBack;
  path = p;
  markSaved();
  return true;
}

std::u32string Document::displayName() const {
  if (!specialName.empty()) return specialName;
  if (!path.empty()) return path.filename().u32string();
  const int n = untitledNumber % 100;
  return U"NONAME" + std::u32string(1, static_cast<char32_t>(U'0' + n / 10)) +
         std::u32string(1, static_cast<char32_t>(U'0' + n % 10)) + U".TXT";
}

void Document::beginStep(EditKind kind, SelState before, bool tryMerge) {
  inStep_ = true;
  stepStarted_ = false;
  stepKind_ = kind;
  stepBefore_ = before;
  stepMerge_ = tryMerge && !mergeBroken_ && !undo_.empty() && redo_.empty() &&
               undo_.back().kind == kind && kind != EditKind::Other && kind != EditKind::Paste;
}

void Document::ensureStep() {
  if (stepStarted_) return;
  stepStarted_ = true;
  if (stepMerge_) return;
  redo_.clear();
  undo_.push_back(Step{nextId_++, stepKind_, {}, stepBefore_, stepBefore_});
}

void Document::attach(DocObserver* o) {
  if (std::find(observers_.begin(), observers_.end(), o) == observers_.end()) observers_.push_back(o);
}

void Document::detach(DocObserver* o) { std::erase(observers_, o); }

void Document::notifyInsert(Pos at, Pos end, DocObserver* source) {
  for (DocObserver* o : observers_) {
    if (o != source) o->textInserted(at, end);
  }
}

void Document::notifyErase(Pos a, Pos b, DocObserver* source) {
  for (DocObserver* o : observers_) {
    if (o != source) o->textErased(a, b);
  }
}

Pos Document::insert(Pos at, std::u32string_view text, DocObserver* source) {
  at = buf.clamp(at);
  if (text.empty()) return at;
  if (inStep_) ensureStep();
  const Pos end = buf.insert(at, text);
  synTouch(at.line);
  ++changes_;
  notifyInsert(at, end, source);
  if (inStep_) {
    auto& ops = undo_.back().ops;
    if (!ops.empty() && ops.back().insert && TextBuffer::endOf(ops.back().at, ops.back().text) == at) {
      ops.back().text += text;
    } else {
      ops.push_back(Op{true, at, std::u32string(text)});
    }
  }
  return end;
}

std::u32string Document::erase(Pos a, Pos b, DocObserver* source) {
  a = buf.clamp(a);
  b = buf.clamp(b);
  if (b < a) std::swap(a, b);
  if (a == b) return {};
  if (inStep_) ensureStep();
  std::u32string removed = buf.text(a, b);
  buf.erase(a, b);
  synTouch(a.line);
  ++changes_;
  notifyErase(a, b, source);
  if (inStep_) {
    auto& ops = undo_.back().ops;
    if (!ops.empty() && !ops.back().insert && ops.back().at == b) {
      // Backspace run: this text sat just before the last removal.
      ops.back().text = removed + ops.back().text;
      ops.back().at = a;
    } else if (!ops.empty() && !ops.back().insert && ops.back().at == a) {
      // Delete run: this text sat just after it.
      ops.back().text += removed;
    } else {
      ops.push_back(Op{false, a, removed});
    }
  }
  return removed;
}

void Document::endStep(SelState after) {
  if (inStep_ && stepStarted_) {
    undo_.back().after = after;
    mergeBroken_ = false;
  }
  inStep_ = false;
  stepStarted_ = false;
}

bool Document::undo(SelState& sel) {
  if (undo_.empty()) return false;
  Step s = std::move(undo_.back());
  undo_.pop_back();
  for (auto it = s.ops.rbegin(); it != s.ops.rend(); ++it) {
    synTouch(it->at.line);
    if (it->insert) {
      const Pos e = TextBuffer::endOf(it->at, it->text);
      buf.erase(it->at, e);
      notifyErase(it->at, e, nullptr);
    } else {
      notifyInsert(it->at, buf.insert(it->at, it->text), nullptr);
    }
  }
  sel = s.before;
  redo_.push_back(std::move(s));
  mergeBroken_ = true;
  ++changes_;
  return true;
}

bool Document::redo(SelState& sel) {
  if (redo_.empty()) return false;
  Step s = std::move(redo_.back());
  redo_.pop_back();
  for (const Op& op : s.ops) {
    synTouch(op.at.line);
    if (op.insert) {
      notifyInsert(op.at, buf.insert(op.at, op.text), nullptr);
    } else {
      const Pos e = TextBuffer::endOf(op.at, op.text);
      buf.erase(op.at, e);
      notifyErase(op.at, e, nullptr);
    }
  }
  sel = s.after;
  undo_.push_back(std::move(s));
  mergeBroken_ = true;
  ++changes_;
  return true;
}

fs::path Document::recoveryPathFor(const fs::path& file) {
  fs::path p = file;
  p += L".edit-recover";
  return p;
}

bool Document::writeRecovery(const fs::path& p, std::u32string& error) const {
  const EncodedText e = encodeText(buf.allText(), encoding, eol);
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  if (f) f.write(e.bytes.data(), static_cast<std::streamsize>(e.bytes.size()));
  f.close();
  if (!f) {
    error = U"Can't write " + pathText(p);
    return false;
  }
  return true;
}

bool Document::readRecovery(const fs::path& p, std::u32string& text, std::u32string& error) {
  std::ifstream f(p, std::ios::binary);
  if (!f) {
    error = U"Can't read " + pathText(p);
    return false;
  }
  const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (f.bad()) {
    error = U"Error while reading " + pathText(p);
    return false;
  }
  text = decodeText(bytes).text;
  return true;
}

void Document::markSaved() {
  savedId_ = currentId();
  mergeBroken_ = true;
}

void Document::resetHistory() {
  undo_.clear();
  redo_.clear();
  savedId_ = 0;
  mergeBroken_ = true;
  ++changes_;
}
