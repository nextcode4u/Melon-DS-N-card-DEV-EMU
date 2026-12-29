// Only scalar types and alignment from libnds are needed by the host FTL.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint8_t u8;
typedef int8_t s8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
#define DTCM_BSS
#define ALIGN(n) __attribute__((aligned(n)))
