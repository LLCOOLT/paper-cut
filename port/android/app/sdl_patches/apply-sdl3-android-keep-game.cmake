# The game keeps running when Android takes its activity back while it is out
# of sight: the file picker (a disc, music files, a folder) or another app in
# front, with "Don't keep activities" on, or a phone short of memory that
# reclaims a stopped activity but keeps the process. SDL ends the game then:
# its onDestroy asks the game thread to quit, waits one second and destroys
# its lifecycle mutex anyway, so a game thread still paused in the background
# locked a destroyed mutex and the app crashed (pthread_mutex_lock on
# Android_LifecycleMutex); and the activity made again for the picker's answer
# closed the app (SDL allows no second activity), so the pick was lost.
# With this patch an activity destroyed without finishing leaves the game
# thread paused as it is, and the next one (the picker's answer, or the app's
# icon) takes it over: its own surface, layout and context, as a return from
# the background does. An activity that finishes (Quit, Back out of the app)
# ends the game as before.
# Run as: cmake -DSDL_SOURCE_DIR=<SDL tree> -P this-file (port/android/app/build.gradle).
if (NOT DEFINED SDL_SOURCE_DIR)
  message(FATAL_ERROR "SDL_SOURCE_DIR is required")
endif ()

set(_file "${SDL_SOURCE_DIR}/android-project/app/src/main/java/org/libsdl/app/SDLActivity.java")
if (NOT EXISTS "${_file}")
  message(FATAL_ERROR "SDL Android activity source is missing: ${_file}")
endif ()

file(READ "${_file}" _source)
set(_marker "Paper Cut: the game kept across a remade activity")
string(FIND "${_source}" "${_marker}" _already_patched)
if (NOT _already_patched EQUAL -1)
  message(STATUS "SDL3 Android keep-game patch already applied")
  return()
endif ()

# 1. The flag: an activity went without finishing and left the game thread running.
set(_old1 "    protected static boolean mActivityCreated = false;")
set(_new1 "    protected static boolean mActivityCreated = false;
    // ${_marker}: set by onDestroy when the activity goes without finishing
    protected static boolean mKeptGame = false;")

# 2. onCreate: a new activity over a kept game takes it over instead of starting (or refusing) another.
set(_old2 "        Log.v(TAG, \"onCreate()\");
        super.onCreate(savedInstanceState);
")
set(_new2 "        Log.v(TAG, \"onCreate()\");
        super.onCreate(savedInstanceState);

        // ${_marker}
        if (mKeptGame && mSDLThread != null && mSDLThread.isAlive() && !mSDLMainFinished && !mBrokenLibraries) {
            mKeptGame = false;
            Log.v(TAG, \"activity re-created: the game thread kept, taken over\");
            takeOverGame();
            return;
        }
        mKeptGame = false;
")

# 3. The take-over: what onCreate sets up for this activity, the game thread and its state left as they are
#    (paused: onResume and the new surface resume it, as after a return from the background).
set(_old3 "    protected void pauseNativeThread() {")
set(_new3 "    // ${_marker}
    private void takeOverGame() {
        mActivityCreated = true;
        mSingleton = this;
        SDL.setContext(this);
        mClipboardHandler = new SDLClipboardHandler();
        mHIDDeviceManager = HIDDeviceManager.acquire(this);
        mTextEdit = null; // (the old one was in the old layout: made again when text input is asked for)
        mSurface = createSDLSurface(this);
        mLayout = new RelativeLayout(this);
        mLayout.addView(mSurface);
        mCurrentRotation = SDLActivity.getCurrentRotation();
        SDLActivity.onNativeRotationChanged(mCurrentRotation);
        mIsResumedCalled = false;
        mHasFocus = true;
        mNextNativeState = NativeState.PAUSED;
        mCurrentNativeState = NativeState.PAUSED;
        setContentView(mLayout);
        setWindowStyle(mFullscreenModeActive); // (the game's own style, as it was: its bars hidden again)
        getWindow().getDecorView().setOnSystemUiVisibilityChangeListener(this);
    }

    protected void pauseNativeThread() {")

# 4. onDestroy: an activity taken back without finishing leaves the game thread alone.
set(_old4 "        if (SDLActivity.mSDLThread != null) {

            // Send Quit event to \"SDLThread\" thread")
set(_new4 "        // ${_marker}
        if (!isFinishing() && SDLActivity.mSDLThread != null && SDLActivity.mSDLThread.isAlive() && !mSDLMainFinished) {
            Log.v(TAG, \"onDestroy(): the activity taken back without finishing; the game thread kept\");
            mKeptGame = true; // (mSurface stays: no longer ready, so nothing resumes the game until a new one is)
            super.onDestroy();
            return;
        }

        if (SDLActivity.mSDLThread != null) {

            // Send Quit event to \"SDLThread\" thread")

foreach (_i 1 2 3 4)
  string(FIND "${_source}" "${_old${_i}}" _at)
  if (_at EQUAL -1)
    message(FATAL_ERROR "SDL3 Android keep-game patch: part ${_i} not found in ${_file} (SDL changed: update the patch)")
  endif ()
  string(REPLACE "${_old${_i}}" "${_new${_i}}" _source "${_source}")
endforeach ()

file(WRITE "${_file}" "${_source}")
message(STATUS "Applied SDL3 Android keep-game patch")
