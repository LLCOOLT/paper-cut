#ifndef PORT_PM64_FRONT_H
#define PORT_PM64_FRONT_H

/* A Paper Mario 64 partner in battle, sprite or TTYD model, is drawn facing left (-x) with its nearer parts at the
 * greater z: Parakarry's near wing in front of his shell, his far wing behind his head. The battle unit's matrix m
 * may turn it half round or mirror it (the host's own model wants that: Yoshi's unit does while he stands in line,
 * and not at the victory), which swaps left and right and near and far. This gives the factors that put it right:
 * *sx for x, so its face looks to where the unit faces (face +1: +x), *sz for z, so its near side stays towards the
 * battle's camera (+z). Both must be used: with x alone every part's order was turned round, the far wing over the
 * beak and the near one behind the shell. */
static inline void portPm64BattleFront(const float (*m)[4], float face, float* sx, float* sz) {
    *sx = -face * (m[0][0] < 0.0f ? -1.0f : 1.0f);
    *sz = m[2][2] < 0.0f ? -1.0f : 1.0f;
}

#endif
