// "Save as...": a file the player names and places (Saves > Export, a settings preset, a crash report's zip).
// Export-after-write: the bytes are made first, then the system asks where they go. A computer's save dialog
// gives a path, written then; iOS's export picker needs the file before it asks (SDL has no dialog there), so
// it is written in tmp/ first and a copy goes where the player picks (Files, iCloud Drive...). Every "save as"
// goes through here, never portShowSaveFileDialog or SDL's (testpass lint: "save and folder pickers on iOS").
#pragma once

#include "port/offscreen.h"
#include "file_util.h"
#include "picked_write.h"
#ifdef __ANDROID__
#include "port/android_pc.h"

#include <string>
#include <thread>
#endif

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdio>
#include <utility>
#include <vector>

namespace portfile {

#ifdef __ANDROID__
// Android's picker gives a document (content://), made empty already: written in place and read back, on a thread of
// its own (a cloud drive's may take seconds; the picker answers on the app's UI thread). One that couldn't be written and
// is empty is deleted again (pickedLeftover)
inline bool writeDocument(const std::string& uri, const std::vector<uint8_t>& bytes) {
  std::string why;
  PickedStore store;
  store.write = [&](const void* data, size_t size) {
    SDL_IOStream* f = SDL_IOFromFile(uri.c_str(), "wb");
    bool ok = f != nullptr && SDL_WriteIO(f, data, size) == size && SDL_FlushIO(f);
    if (!ok) {
      why = SDL_GetError();
    }
    if (f != nullptr) {
      (void)syncToDisk(f); // (a pipe to another app has nothing to sync)
      if (!SDL_CloseIO(f)) {
        ok = false;
        why = SDL_GetError();
      }
    }
    return ok;
  };
  store.read = [&](std::vector<uint8_t>& out) {
    SDL_IOStream* f = SDL_IOFromFile(uri.c_str(), "rb");
    if (f == nullptr) {
      return false;
    }
    SDL_CloseIO(f);
    out = readAll(uri);
    return true;
  };
  store.wait = [](int ms) { SDL_Delay(static_cast<Uint32>(ms)); };
  const Picked got = writePicked(store, bytes.data(), bytes.size());
  static const char* const kSaid[] = {"whole, read back", "written (it can't be read back)", "came out short", "failed"};
  std::printf("[export] %zu bytes to the picked document: %s%s%s\n", bytes.size(), kSaid[static_cast<int>(got)],
              why.empty() ? "" : ": ", why.c_str());
  std::fflush(stdout);
  if (pickedOk(got)) {
    return true;
  }
  if (pickedLeftover(store, got)) {
    portAndroidDeleteDocument(uri.c_str());
  }
  SDL_SetError("%s", got == Picked::kShort ? "written, but it couldn't be checked: it may be empty or cut short" : why.c_str());
  return false;
}
#endif

// done(userdata, files, filter) answers as SDL's save dialog does, after the write: files[0] the path the
// bytes are in now; an empty list: cancelled, nothing written; files null: failed, SDL_GetError says why (the
// dialog's or the write's). It may run on another thread (the dialog's own on Windows). Offscreen: nothing
// shown and done never called, as a picker still open.
inline void exportFile(SDL_DialogFileCallback done, void* userdata, const SDL_DialogFileFilter* filters, int nfilters,
                       const char* name, std::vector<uint8_t> bytes) {
  if (portOffscreen()
#if PORT_OWN_PICKER
      && !portPickerOursFirst() // (tests: our own browser is drawn offscreen too)
#endif
  ) {
    std::printf("[offscreen] save picker: not shown\n");
    return;
  }
#if defined(__APPLE__) && TARGET_OS_IPHONE
  (void)filters;
  (void)nfilters;
  portIosExportFile(done, userdata, name, bytes.data(), bytes.size());
#else
  struct Job {
    std::vector<uint8_t> bytes;
    SDL_DialogFileCallback done;
    void* userdata;
  };
  Job* job = new Job{std::move(bytes), done, userdata};
#ifdef __ANDROID__
  portAndroidSaveName(name);
#endif
  portShowSaveFileDialog(
      [](void* p, const char* const* files, int filter) {
        Job* written = static_cast<Job*>(p);
#ifdef __ANDROID__
        if (files != nullptr && files[0] != nullptr && PORT_ANDROID_IS_CONTENT_URI(files[0])) {
          std::thread([written, uri = std::string(files[0]), filter] {
            const char* const there[] = {uri.c_str(), nullptr};
            written->done(written->userdata, writeDocument(uri, written->bytes) ? there : nullptr, filter);
            delete written;
          }).detach();
          return;
        }
#endif
        const char* const* answer = files;
        if (files != nullptr && files[0] != nullptr &&
            !writeAll(files[0], written->bytes.data(), written->bytes.size())) {
          answer = nullptr; // (SDL_GetError: writeAll's)
        }
        written->done(written->userdata, answer, filter);
        delete written;
      },
      job, SDL_GetKeyboardFocus(), filters, nfilters, name);
#endif
}

} // namespace portfile
