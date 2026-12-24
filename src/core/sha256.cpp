#include "core/sha256.h"
#include <windows.h>
#include <bcrypt.h>
#include <vector>

namespace snl::sha256 {

std::string hex(const std::uint8_t digest[32]) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out(64, '0');
  for (int i = 0; i < 32; ++i) {
    out[static_cast<std::size_t>(2 * i)] = kDigits[(digest[i] >> 4) & 0xF];
    out[static_cast<std::size_t>(2 * i + 1)] = kDigits[digest[i] & 0xF];
  }
  return out;
}

std::optional<std::string> hash_bytes(const void* data, std::size_t size) {
  BCRYPT_ALG_HANDLE alg = nullptr;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return std::nullopt;
  BCRYPT_HASH_HANDLE hash = nullptr;
  std::optional<std::string> result;
  if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) >= 0) {
    if (size == 0 || BCryptHashData(hash, static_cast<PUCHAR>(const_cast<void*>(data)),
                                    static_cast<ULONG>(size), 0) >= 0) {
      std::uint8_t digest[32]{};
      if (BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0) {
        result = hex(digest);
      }
    }
    BCryptDestroyHash(hash);
  }
  BCryptCloseAlgorithmProvider(alg, 0);
  return result;
}

std::optional<std::string> hash_file(const std::filesystem::path& path) {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
  if (h == INVALID_HANDLE_VALUE) return std::nullopt;

  BCRYPT_ALG_HANDLE alg = nullptr;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) {
    CloseHandle(h);
    return std::nullopt;
  }
  BCRYPT_HASH_HANDLE hash = nullptr;
  std::optional<std::string> result;
  if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) >= 0) {
    std::vector<unsigned char> buf(64 * 1024);
    bool ok = true;
    for (;;) {
      DWORD got = 0;
      if (!ReadFile(h, buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr)) {
        ok = false;
        break;
      }
      if (got == 0) break;
      if (BCryptHashData(hash, buf.data(), got, 0) < 0) {
        ok = false;
        break;
      }
    }
    if (ok) {
      std::uint8_t digest[32]{};
      if (BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0) {
        result = hex(digest);
      }
    }
    BCryptDestroyHash(hash);
  }
  BCryptCloseAlgorithmProvider(alg, 0);
  CloseHandle(h);
  return result;
}

}  // namespace snl::sha256
