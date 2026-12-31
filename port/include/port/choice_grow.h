#ifndef PORT_CHOICE_GROW_H
#define PORT_CHOICE_GROW_H

/* How much each side of the remake's choice window moves out for its rows (port/src/aurora/remake_labels_aurora.c
 * portRemakeChoiceLayout), all in 2D units, places from the window's middle: textW the widest row's letters, cancelW
 * the cancel row's (0 no such row), boxX the middle of the rows' text box, boxW its width, faceW the buttons' faces,
 * keyLeft the left edge of the cancel row's button mark, halfW half the window. The rows stay centred in the text
 * box as it grows; the mark goes out with the window's side. */
static inline float portChoiceGrow(float textW, float cancelW, float boxX, float boxW, float faceW, float keyLeft,
                                   float halfW) {
    float grow = 0.5f * (textW - boxW);
    const float face = 0.5f * (textW + 24.0f - faceW); /* (on its button's face too) */
    const float mark = cancelW > 0.0f ? boxX + 0.5f * cancelW + 3.0f - keyLeft : 0.0f; /* (3 between them) */
    grow = face > grow ? face : grow;
    grow = mark > grow ? mark : grow;
    grow = grow > 300.0f - halfW ? 300.0f - halfW : grow; /* (at most the 4:3 frame) */
    return grow < 0.0f ? 0.0f : grow;
}

#endif
