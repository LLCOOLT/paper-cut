/* The partner's hints that know the place: the choice (port/include/port/partner_hints.h). Plain rules, no game */
#include <string.h>

#include "port/partner_hints.h"

/* the next name of a list by comma into out, *neg its minus sign; the rest of the list, NULL at its end */
static const char* nextOf(const char* s, char* out, size_t size, int* neg) {
    size_t n = 0;
    while (*s == ',' || *s == ' ') {
        s++;
    }
    if (*s == '\0') {
        return NULL;
    }
    *neg = *s == '-';
    s += *neg;
    for (; *s != '\0' && *s != ','; s++) {
        if (*s != ' ' && n + 1 < size) {
            out[n++] = *s;
        }
    }
    out[n] = '\0';
    return s;
}

static int inPlace(const char* name, const char* room) {
    const size_t n = strlen(name);
    if (n <= 3) { /* (an area) */
        return strncmp(room, name, n) == 0 && (room[n] == '_' || room[n] == '\0');
    }
    return strcmp(room, name) == 0;
}

/* a list of places or boxes: 1 fits, 0 names nothing, -1 not there */
static int fits(const char* list, const PhNow* now, int boxes) {
    char name[96];
    int neg, names = 0, wants = 0, in = 0;
    if (list == NULL) {
        return 0;
    }
    while ((list = nextOf(list, name, sizeof(name), &neg)) != NULL) {
        const int hit = boxes ? now->inBox != NULL && now->inBox(now->user, name) : inPlace(name, now->room);
        names = 1;
        if (neg && hit) {
            return -1;
        }
        wants |= !neg;
        in |= !neg && hit;
    }
    return !names ? 0 : in || !wants ? 1 : -1;
}

/* the row's condition: 1 holds, 0 doesn't, -1 can't say */
static int holds(const PhRow* r, const PhNow* now) {
    const char* list = r->flags;
    char name[96];
    int neg, any = 0, unsure = 0;
    if (r->kind == PH_NONE || r->kind == PH_TRUE) {
        return 1;
    }
    if (r->kind != PH_ALL && r->kind != PH_ANY) {
        return -1; /* (a script's answer) */
    }
    while (list != NULL && (list = nextOf(list, name, sizeof(name), &neg)) != NULL) {
        int v = now->flag != NULL ? now->flag(now->user, name) : -1;
        any = 1;
        if (v < 0) {
            unsure = 1;
            continue;
        }
        v = (v != 0) != neg;
        if (v && r->kind == PH_ANY) {
            return 1;
        }
        if (!v && r->kind == PH_ALL) {
            return 0;
        }
    }
    return !any ? 1 : unsure ? -1 : r->kind == PH_ALL;
}

/* its score with its condition held, -1 out of the question here */
static int scoreOf(const PhRow* r, const PhNow* now) {
    const int to = r->to >= 0 ? r->to : r->from;
    int score, box, place;
    if (r->from < 0 || now->step < r->from || now->step > to || (r->have != 0 && !(now->have >> r->have & 1)) ||
        (r->out != 0 && r->out != now->out) || (now->skip != NULL && now->skip(now->user, r->label))) {
        return -1;
    }
    box = fits(r->boxes, now, 1);
    place = fits(r->places, now, 0);
    if (box == 1) {
        score = 2;
    } else if (place == 1) {
        score = 1;
    } else if (box != 0 || place != 0) {
        return -1;
    } else {
        score = 0;
    }
    return score + (r->out != 0 ? 3 : 0) + (r->kind != PH_NONE ? 6 : 0);
}

int phPick(const PhRow* rows, int n, const PhNow* now, int* unsure) {
    int i, best = -1, bestScore = 0, left = 0, randoms = 0, out = -1, outScore = 0;
    for (i = 0; i < n; i++) {
        const int score = scoreOf(&rows[i], now);
        const int h = score >= 0 ? holds(&rows[i], now) : 0;
        if (h > 0) {
            left++;
            randoms += rows[i].priority == PH_RANDOM;
            if (best < 0 || score > bestScore || (score == bestScore && rows[i].priority > rows[best].priority)) {
                best = i;
                bestScore = score;
            }
        } else if (h < 0 && (out < 0 || score > outScore || (score == outScore && rows[i].priority > rows[out].priority))) {
            out = i;
            outScore = score;
        }
    }
    if (unsure != NULL) {
        *unsure = out >= 0 && (best < 0 || outScore > bestScore ||
                               (outScore == bestScore && rows[out].priority > rows[best].priority))
                      ? out
                      : -1;
    }
    if (left > 0 && randoms == left) {
        int at = (int)(now->random % (unsigned)left);
        for (i = 0; i < n; i++) {
            if (scoreOf(&rows[i], now) >= 0 && holds(&rows[i], now) > 0 && at-- == 0) {
                return i;
            }
        }
    }
    return best;
}
