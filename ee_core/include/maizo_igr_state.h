/* MAIZO In-Game PRO state model, fixed footprint, host-testable. */
#ifndef MAIZO_IGR_STATE_H
#define MAIZO_IGR_STATE_H
#include "maizo_effects.h"
#include "maizo_filter_intent.h"
enum { MZ_PAGE_MAIN,
       MZ_PAGE_VIDEO,
       MZ_PAGE_PADS,
       MZ_PAGE_GAME,
       MZ_PAGE_SYSTEM,
       MZ_PAGE_FILTERS,
       MZ_PAGE_GS_STATUS,
       MZ_PAGE_CHEATS,
       MZ_PAGE_EFFECTS_1,
       MZ_PAGE_EFFECTS_2 };
enum { MZ_VIDEO_NONE = 0,
       MZ_VIDEO_GSM = 1,
       MZ_VIDEO_NATIVE = 2 };
enum { MZ_ACTION_NONE,
       MZ_ACTION_RESUME,
       MZ_ACTION_EXIT,
       MZ_ACTION_POWEROFF,
       MZ_ACTION_SAVE_EXIT };
enum { MZ_KEY_UP = 0x0010,
       MZ_KEY_DOWN = 0x0040,
       MZ_KEY_LEFT = 0x0080,
       MZ_KEY_RIGHT = 0x0020,
       MZ_KEY_OK = 0x4000,
       MZ_KEY_BACK = 0x2000,
       MZ_KEY_START = 0x0008 };
typedef struct
{
    int page, selected, confirm, field_fix;
    int width, height, x, y, changed, legacy_geometry;
    int filter_mode, filter_caps, filter_changed;
    unsigned int draw_caps, draw_modes, draw_changed;
    unsigned int effect_caps, effect_reduced, effect_modes, effect_choice;
    unsigned int frame480i_caps, frame480i_mode, frame480i_changed;
    unsigned int video_caps, native_field_caps, field_changed, save_caps, cheat_caps, cheat_paused, cheat_changed, live_count, live_choice;
} maizo_igr_state_t;
static void maizoIgrStateInit(maizo_igr_state_t *s, int field_fix)
{
    s->page = MZ_PAGE_MAIN;
    s->selected = 0;
    s->confirm = 0;
    s->field_fix = !!field_fix;
    s->width = s->height = s->x = s->y = 0;
    s->changed = s->legacy_geometry = 0;
    s->filter_mode = s->filter_caps = s->filter_changed = 0;
    s->draw_caps = s->draw_modes = s->draw_changed = 0;
    s->effect_caps = s->effect_reduced = s->effect_modes = s->effect_choice = 0;
    s->frame480i_caps = s->frame480i_mode = s->frame480i_changed = 0;
    s->video_caps = s->native_field_caps = s->field_changed = s->save_caps = 0;
    s->cheat_caps = s->cheat_paused = s->cheat_changed = s->live_count = s->live_choice = 0;
}
static int maizoIgrPageCount(int page)
{
    switch (page) {
        case MZ_PAGE_MAIN:
            return 6;
        case MZ_PAGE_VIDEO:
            return 9;
        case MZ_PAGE_PADS:
            return 2;
        case MZ_PAGE_GAME:
            return 3;
        case MZ_PAGE_SYSTEM:
            return 5;
        case MZ_PAGE_FILTERS:
            return 9;
        case MZ_PAGE_GS_STATUS:
            return 4;
        case MZ_PAGE_EFFECTS_1:
        case MZ_PAGE_EFFECTS_2:
            return 9;
        default:
            return 1;
    }
}
static int maizoIgrBound(int v, int low, int high) { return v < low ? low : v > high ? high :
                                                                                       v; }
static int maizoIgrStep(maizo_igr_state_t *s, unsigned int pressed)
{
    int *v = 0, min = 0, max = 0, delta = 0, n = maizoIgrPageCount(s->page);
    if (s->page == MZ_PAGE_CHEATS)
        n = s->live_count + 1;
    if (pressed & MZ_KEY_START)
        return MZ_ACTION_RESUME;
    if (pressed & MZ_KEY_BACK) {
        if (s->page == MZ_PAGE_MAIN)
            return MZ_ACTION_RESUME;
        if (s->page == MZ_PAGE_CHEATS) {
            s->page = MZ_PAGE_GAME;
            s->selected = 1;
            return MZ_ACTION_NONE;
        }
        if (s->page == MZ_PAGE_GS_STATUS) {
            s->page = MZ_PAGE_FILTERS;
            s->selected = 6;
            return MZ_ACTION_NONE;
        }
        if (s->page == MZ_PAGE_EFFECTS_1 || s->page == MZ_PAGE_EFFECTS_2) {
            s->page = MZ_PAGE_GS_STATUS;
            s->selected = 3;
            return MZ_ACTION_NONE;
        }
        s->page = MZ_PAGE_MAIN;
        s->selected = 0;
        s->confirm = 0;
        return MZ_ACTION_NONE;
    }
    if (pressed & (MZ_KEY_UP | MZ_KEY_DOWN)) {
        s->selected = (s->selected + (pressed & MZ_KEY_UP ? n - 1 : 1)) % n;
        s->confirm = 0;
        return MZ_ACTION_NONE;
    }
    if (s->page == MZ_PAGE_VIDEO && (pressed & (MZ_KEY_LEFT | MZ_KEY_RIGHT))) {
        if (s->selected == 5 && s->native_field_caps) {
            s->field_fix ^= 1;
            s->field_changed = 1;
            return MZ_ACTION_NONE;
        }
        if (!s->video_caps)
            return MZ_ACTION_NONE;
        delta = pressed & MZ_KEY_RIGHT ? 1 : -1;
        if (pressed & 0x0800u)
            delta *= 4; /* R1 + direction: coarse step */
        switch (s->selected) {
            case 0:
                v = &s->width;
                break;
            case 1:
                v = &s->height;
                break;
            case 2:
                v = &s->x;
                min = -32;
                max = 31;
                break;
            case 3:
                v = &s->y;
                min = -32;
                max = 31;
                break;
            case 5:
                if (s->video_caps == MZ_VIDEO_GSM) {
                    s->field_fix ^= 1;
                    s->changed = 1;
                }
                return MZ_ACTION_NONE;
            default:
                return MZ_ACTION_NONE;
        }
        if (v) {
            int next;
            if (s->selected < 2) {
                min = -32;
                max = 31;
                /* Native size arrows are crop only. Integer zoom is an
                 * explicit X action, not a one-step size increment. */
                if (s->video_caps == MZ_VIDEO_NATIVE) {
                    if (*v > 0)
                        return MZ_ACTION_NONE;
                    max = 0;
                }
            }
            next = maizoIgrBound(*v + delta, min, max);
            if (next != *v) {
                *v = next;
                s->changed = 1;
            }
        }
        return MZ_ACTION_NONE;
    }
    /* LEFT on a drawing filter retains the previous manual alternative;
     * X always cycles OFF/AUTO/FORCADO, even without a registered route. */
    if (pressed & MZ_KEY_LEFT) {
        int index = -1;
        if (s->page == MZ_PAGE_FILTERS && s->selected >= 3 && s->selected <= 5)
            index = s->selected - 3;
        if (s->page == MZ_PAGE_GS_STATUS && (s->selected == 1 || s->selected == 2))
            index = s->selected + 2;
        if (index >= 0) {
            unsigned i = (unsigned)index;
            s->draw_modes = mzIntentPut(s->draw_modes, i,
                                        mzIntentGet(s->draw_modes, i) == MZ_INTENT_ALT ? MZ_INTENT_OFF : MZ_INTENT_ALT);
            s->draw_changed |= 1u << i;
            return MZ_ACTION_NONE;
        }
    }
    if (!(pressed & MZ_KEY_OK))
        return MZ_ACTION_NONE;
    if (s->page == MZ_PAGE_MAIN) {
        if (s->selected == 0)
            return MZ_ACTION_RESUME;
        if (s->selected == 5) {
            s->page = MZ_PAGE_SYSTEM;
            s->selected = 1;
            return MZ_ACTION_NONE;
        }
        s->page = s->selected;
        s->selected = 0;
        return MZ_ACTION_NONE;
    }
    if (s->page == MZ_PAGE_VIDEO) {
        if (s->selected < 2 && s->video_caps == MZ_VIDEO_NATIVE) {
            int *axis = s->selected ? &s->height : &s->width;
            *axis = *axis > 0 ? 0 : 1;
            s->changed = 1;
        } else if (s->selected == 4 && s->video_caps) {
            if (s->video_caps == MZ_VIDEO_NATIVE) {
                int v = (s->width || s->height) ? 0 : -12;
                s->width = s->height = v;
            } else
                s->width = s->width == 0 ? 18 : 0;
            s->changed = 1;
        } else if (s->selected == 5 && s->native_field_caps) {
            s->field_fix ^= 1;
            s->field_changed = 1;
        } else if (s->selected == 5 && s->video_caps == MZ_VIDEO_GSM) {
            s->field_fix ^= 1;
            s->changed = 1;
        } else if (s->selected == 6) {
            s->page = MZ_PAGE_FILTERS;
            s->selected = 0;
        } else if (s->selected == 7 && s->video_caps) {
            s->width = s->height = s->x = s->y = s->legacy_geometry = 0;
            s->changed = 1;
        } else if (s->selected == 8) {
            s->page = MZ_PAGE_MAIN;
            s->selected = 1;
        }
    } else if (s->page == MZ_PAGE_FILTERS) {
        if (s->selected < 3) {
            /* Deflicker/Smooth share one scanout route; Sharp is exclusive.
             * Preserve intent even when the current mode cannot apply it. */
            unsigned i = s->selected == 1 ? 5u : 6u;
            unsigned next = mzIntentNext(mzIntentGet(s->draw_modes, i));
            s->draw_modes = mzIntentPut(s->draw_modes, i, next);
            if (next)
                s->draw_modes = mzIntentPut(s->draw_modes, i == 5 ? 6u : 5u, 0);
            s->filter_changed = 1;
            return MZ_ACTION_NONE;
        } else if (s->selected >= 3 && s->selected <= 5) {
            unsigned i = (unsigned)s->selected - 3u;
            s->draw_modes = mzIntentPut(s->draw_modes, i, mzIntentNext(mzIntentGet(s->draw_modes, i)));
            s->draw_changed |= 1u << i;
            return MZ_ACTION_NONE;
        } else if (s->selected == 6) {
            s->page = MZ_PAGE_GS_STATUS;
            s->selected = 0;
            return MZ_ACTION_NONE;
        } else if (s->selected == 7) {
            if (s->frame480i_caps) {
                s->frame480i_mode ^= 1u;
                s->frame480i_changed = 1u;
            }
            return MZ_ACTION_NONE;
        } else if (s->selected == 8) {
            s->page = MZ_PAGE_VIDEO;
            s->selected = 6;
            return MZ_ACTION_NONE;
        }
    } else if (s->page == MZ_PAGE_GS_STATUS) {
        if (s->selected == 1 || s->selected == 2) {
            unsigned i = (unsigned)s->selected + 2u;
            s->draw_modes = mzIntentPut(s->draw_modes, i, mzIntentNext(mzIntentGet(s->draw_modes, i)));
            s->draw_changed |= 1u << i;
        } else if (s->selected == 3) {
            s->page = MZ_PAGE_EFFECTS_1;
            s->selected = 0;
        } else {
            s->page = MZ_PAGE_FILTERS;
            s->selected = 6;
        }
    } else if (s->page == MZ_PAGE_EFFECTS_1 || s->page == MZ_PAGE_EFFECTS_2) {
        if (s->selected < 7) {
            unsigned id = s->selected + (s->page == MZ_PAGE_EFFECTS_2 ? 7 : 0);
            s->effect_modes = mzIntentPut(s->effect_modes, id, mzIntentNext(mzIntentGet(s->effect_modes, id)));
            s->effect_choice = id + 1;
        } else if (s->selected == 7) {
            s->page = s->page == MZ_PAGE_EFFECTS_1 ? MZ_PAGE_EFFECTS_2 : MZ_PAGE_EFFECTS_1;
            s->selected = 0;
        } else {
            s->page = MZ_PAGE_GS_STATUS;
            s->selected = 3;
        }
    } else if (s->page == MZ_PAGE_PADS) {
        if (s->selected == 1) {
            s->page = MZ_PAGE_MAIN;
            s->selected = 2;
        }
    } else if (s->page == MZ_PAGE_GAME) {
        if (s->selected == 0 && s->cheat_caps) {
            s->cheat_paused ^= 1u;
            s->cheat_changed = 1u;
        }
        if (s->selected == 1 && s->live_count) {
            s->page = MZ_PAGE_CHEATS;
            s->selected = 0;
        }
        if (s->selected == 2) {
            s->page = MZ_PAGE_MAIN;
            s->selected = 3;
        }
    } else if (s->page == MZ_PAGE_CHEATS) {
        if ((unsigned)s->selected < s->live_count)
            s->live_choice = s->selected + 1;
        else {
            s->page = MZ_PAGE_GAME;
            s->selected = 1;
        }
    } else if (s->page == MZ_PAGE_SYSTEM) {
        if (s->selected == 0)
            return MZ_ACTION_RESUME;
        if (s->selected == 1 || s->selected == 2) {
            if (s->confirm == s->selected + 1)
                return s->selected == 1 ? MZ_ACTION_EXIT : MZ_ACTION_POWEROFF;
            s->confirm = s->selected + 1;
        } else if (s->selected == 3) {
            s->page = MZ_PAGE_MAIN;
            s->selected = 4;
        } else if (s->selected == 4 && s->save_caps) {
            if (s->confirm == 5)
                return MZ_ACTION_SAVE_EXIT;
            s->confirm = 5;
        }
    }
    return MZ_ACTION_NONE;
}
#endif
