// The finale's light, frame by frame (remake_finale.inc; sublight_finale.h). After sublight.inc by name: it settles the
// moved light as a slot's change does.

void portRemake3dFinaleLoad(void) { sFinale = Finale{}; }

void portRemake3dFinaleMark(int what) {
  Finale& f = sFinale;
  if (what == PORT_FINALE_DARK) {
    f.counting = true;
  } else if (what == PORT_FINALE_LATE && !f.second) {
    f.second = f.moved = true;
  } else if (what == PORT_FINALE_STARS && f.starFrames < 0) {
    f.starFrames = 0;
  }
}

void portRemake3dFinaleTick(void) {
  Finale& f = sFinale;
  if (f.room == nullptr || !f.on || sRoom == nullptr || !sRoomModel || sInBattleStage || portIsPaused()) {
    return;
  }
  if (f.starFrames >= 0) {
    f.starFrames = std::min(f.starFrames + 1, 1 << 20);
  }
  if (!f.counting || f.voices || !f.room->counts) {
    return;
  }
  f.frames = std::min(f.frames + 1, 1 << 20); // (the hands' fingers move on after the list's end)
  if (f.counter >= f.last) {
    return;
  }
  const int c = rfin::counterAt(f.frames, f.last);
  if (c == f.counter) {
    return;
  }
  const rfin::State was = f.st;
  while (f.counter < c) {
    f.counter++;
    rfin::step(f.st, f.ev, f.n, float(f.counter));
  }
  if (f.st.reached == was.reached && f.st.toward == was.toward && f.st.share == was.share) {
    return;
  }
  finaleApply();
  const bool whole = f.st.reached != was.reached;
  if (whole) {
    RLOG("light %s: the finale's step %d: wholly %s", sRoom->remake, f.counter, rprm::target().c_str());
  }
  subp::settle(false, placeProbes() || whole);
}

int portRemake3dFinaleFigures(void) {
  return sFinale.on && (sFinale.voices || !sFinale.room->counts || sFinale.hands.on) && portRemake3dRoomActive() ? 1 : 0;
}
