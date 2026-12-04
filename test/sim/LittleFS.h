// shim: LittleFS.h - sistema de arquivos EM MEMÓRIA para o simulador.
// O cenário põe arquivos em simfs::arquivos() antes do setup() (ex.: um /catalogo.json) e pode simular uma flash
// que não monta (simfs::montavel = false). Só leitura por enquanto (é o que o firmware usa).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>

namespace simfs {
inline std::map<std::string, std::string>& arquivos() {
  static std::map<std::string, std::string> a;
  return a;
}
inline bool montavel = true;
}  // namespace simfs

class File {
 public:
  File() = default;
  explicit File(std::shared_ptr<const std::string> d) : dados_(std::move(d)) {}
  explicit operator bool() const { return (bool)dados_; }
  size_t size() const { return dados_ ? dados_->size() : 0; }
  size_t read(uint8_t* buf, size_t n) {
    if (!dados_ || pos_ >= dados_->size()) return 0;
    const size_t k = std::min(n, dados_->size() - pos_);
    memcpy(buf, dados_->data() + pos_, k);
    pos_ += k;
    return k;
  }
  void close() { dados_.reset(); }

 private:
  std::shared_ptr<const std::string> dados_;
  size_t pos_ = 0;
};

class LittleFSClass {
 public:
  bool begin(bool /*formatarSeFalhar*/ = false) { return simfs::montavel; }
  bool exists(const char* caminho) { return simfs::arquivos().count(caminho) > 0; }
  File open(const char* caminho, const char* /*modo*/ = "r") {
    auto it = simfs::arquivos().find(caminho);
    if (it == simfs::arquivos().end()) return File();
    return File(std::make_shared<const std::string>(it->second));
  }
};
inline LittleFSClass LittleFS;
