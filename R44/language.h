#pragma once
// Set at build time. The two editions share the same files and data formats.
#if defined(SD_ZH) == defined(SD_EN)
#error Select exactly one interface language
#endif
#ifdef SD_ZH
#define SD_TEXT(zh, en) zh
#else
#define SD_TEXT(zh, en) en
#endif
