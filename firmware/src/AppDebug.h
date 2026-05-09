#pragma once

#include <Arduino.h>

#ifndef APP_DEBUG
#define APP_DEBUG 1
#endif

#if APP_DEBUG
#define APP_LOG(tag, fmt, ...) Serial.printf("[%s] " fmt "\n", tag, ##__VA_ARGS__)
#else
#define APP_LOG(tag, fmt, ...)
#endif
