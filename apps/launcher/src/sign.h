// Ed25519 check of an app: the signature covers a short text (id, version, size, SHA-256 of the .bin), not the whole file,
// because the file does not fit in RAM. Whoever changes a byte of the .bin changes the SHA-256 and the signature fails;
// whoever edits id/version/size in the manifest fails the same way.
#pragma once
#include <stdint.h>
#include <string>
#include <monocypher.h>
#include <monocypher-ed25519.h>
#include "hex.h"

namespace lc {

enum Verdict : uint8_t {
  V_OK,
  V_NO_SIG,        // no .sig file next to the .bin (unsigned app)
  V_SIG_FORMAT,    // .sig is not 64 bytes
  V_BAD_SIG,       // wrong signature: file changed, forged, or signed with another key
  V_NO_MANIFEST,   // no readable manifest: id/version unknown
  V_SIZE_MISMATCH, // manifest size differs from the .bin size
  V_TOO_BIG,       // does not fit the app partition
  V_BAD_IMAGE,     // not a valid ESP32 app image
  V_NO_BIN, V_NO_SD, V_IO,
  V_HASH_CHANGED   // file changed while it was being written
};

inline const char* verdictText(Verdict v, int lang /*0 ru, 1 en*/) {
  switch (v) {
    case V_OK:            return lang ? "Signature OK" : "Подпись верна";
    case V_NO_SIG:        return lang ? "Unsigned app: no .sig file. Refused." : "Приложение без подписи: нет файла .sig. Запуск отклонён.";
    case V_SIG_FORMAT:    return lang ? "Bad .sig file (must be 64 bytes). Refused." : "Файл .sig повреждён (нужно 64 байта). Запуск отклонён.";
    case V_BAD_SIG:       return lang ? "Signature is wrong: the file was changed or signed with another key. Refused." : "Подпись не подходит: файл изменён или подписан чужим ключом. Запуск отклонён.";
    case V_NO_MANIFEST:   return lang ? "No manifest (.json): app id and version unknown. Refused." : "Нет манифеста (.json): неизвестны имя и версия. Запуск отклонён.";
    case V_SIZE_MISMATCH: return lang ? "File size differs from the manifest. Refused." : "Размер файла не совпадает с манифестом. Запуск отклонён.";
    case V_TOO_BIG:       return lang ? "App is too big for the app partition." : "Приложение не помещается в раздел приложения.";
    case V_BAD_IMAGE:     return lang ? "Not a valid ESP32 app image." : "Это не образ приложения ESP32.";
    case V_NO_BIN:        return lang ? "App file (.bin) not found on the card." : "Файл приложения (.bin) не найден на карте.";
    case V_NO_SD:         return lang ? "No SD card. Insert a card with /apps." : "Нет SD-карты. Вставьте карту с папкой /apps.";
    case V_IO:            return lang ? "Read or write error." : "Ошибка чтения или записи.";
    case V_HASH_CHANGED:  return lang ? "The file changed while writing. Nothing was started." : "Файл изменился во время записи. Ничего не запущено.";
  }
  return "?";
}

constexpr const char* kSignDomain = "cardputer-app-v1";

inline std::string signedMessage(const std::string& id, const std::string& version, uint32_t size, const uint8_t sha[32]) {
  return std::string(kSignDomain) + "\n" + id + "\n" + version + "\n" + std::to_string(size) + "\n" + toHex(sha, 32) + "\n";
}

// sigLen is what was read from the .sig file; anything other than 64 bytes is rejected before the maths.
inline Verdict verifyApp(const uint8_t pubKey[32], const uint8_t* sig, size_t sigLen, const std::string& id,
                         const std::string& version, uint32_t size, const uint8_t sha[32]) {
  if (!sig || sigLen == 0) return V_NO_SIG;
  if (sigLen != 64) return V_SIG_FORMAT;
  std::string m = signedMessage(id, version, size, sha);
  return crypto_ed25519_check(sig, pubKey, (const uint8_t*)m.data(), m.size()) == 0 ? V_OK : V_BAD_SIG;
}

}  // namespace lc
