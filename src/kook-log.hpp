/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include <string>

struct ICore;

// Safe to call from any thread.  Messages from the network threads are queued
// and written by KOOKLogFlush on the server thread: SA-MP's logprintf is not
// thread-safe, and writing from another thread can crash other plugins.
void KOOKLogWarning(ICore* core, const std::string& message);
void KOOKLogMessage(ICore* core, const std::string& message);

// Marks the calling thread as the server thread.  Call it once while loading.
void KOOKLogSetMainThread();
// Writes the queued messages.  Call it on every server tick.
void KOOKLogFlush(ICore* core);

// File logging (logs/kook-bridge.log) with single-generation rotation at
// startup.  Init is idempotent and failure-tolerant: if the log directory
// cannot be opened the plugin keeps console-only logging.  Shutdown must
// run after every network thread has stopped.
void KOOKLogInitFile();
void KOOKLogShutdownFile();

// Verbose diagnostics, gated behind KBR_SetDebugMode.  Messages go through
// the same console+file pipeline as regular logs when enabled, and cost
// nothing when disabled.
void KOOKLogSetDebug(bool enabled);
bool KOOKLogDebugEnabled();
void KOOKLogDebug(ICore* core, const std::string& message);
