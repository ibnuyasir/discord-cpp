/**
 * @file httplib_impl.cpp
 * @brief Single compilation unit untuk cpp-httplib implementation.
 *
 * cpp-httplib adalah header-only library, tapi untuk menghindari
 * multiple definition errors saat di-include dari banyak .cpp files,
 * kita compile implementasinya SEKALI di sini.
 *
 * Semua file lain yang butuh httplib cukup include <httplib.h>
 * TANPA define CPPHTTPLIB_IMPLEMENTATION.
 *
 * Build: file ini HARUS masuk ke daftar SOURCES di CMakeLists.txt.
 */

#define CPPHTTPLIB_OPENSSL_SUPPORT
#define CPPHTTPLIB_IMPLEMENTATION
#include <httplib.h>