#pragma once
#include "core.h"
#include "resolve.h"

void WriteJson(const Dump& d, const char* path);
void WriteHeader(const Dump& d, uint64_t list, int cnt, uint32_t nameOff,
    uint32_t idOff, uint32_t piOff, const char* path);
std::string ReadWholeFile(const char* p);
uint64_t JsonRva(const std::string& all, const char* key);