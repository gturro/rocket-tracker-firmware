#pragma once

#include "Logger.h"

// Initialize before any producers start; drain from one task only.
bool beginEspLogQueue();
void espLogSink(Logger::Level level, const char* tag, const char* message);
void drainEspLogQueue();
