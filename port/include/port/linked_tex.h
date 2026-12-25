#ifndef PORT_LINKED_TEX_H
#define PORT_LINKED_TEX_H
/* HD texture packs for the linked games' own pictures (port/settings/features/linked_tex.cpp, docs/MODDING.md
 * "Packs for the linked games"), each game's packs in a folder of its own in the textures folder, matched by the
 * names that game's community packs already use:
 *
 *   <user>/textures/pm64/<pack>/   Paper Mario 64: Rice / GLideN64 hi-res names
 *                                  (PAPER MARIO#<crc>#<fmt>#<siz>[#<palette crc>]_all.png, _ciByRGBA, _rgb + _a)
 *   <user>/textures/spm/<pack>/    Super Paper Mario: Dolphin's names (tex1_..., as the TTYD packs), for the textures
 *                                  of SPM's own files the game is handed
 *   <user>/textures/ss/<pack>/     Sticker Star: Citra / Azahar names with its new hash (tex1_<w>x<h>_<hash>_<fmt>,
 *                                  the pack's pack.json "use_new_hash": true)
 *
 * A pack is a folder or a .zip; each is on or off in <user>/texture_packs_<game>.txt (one "off <pack>" line each, as
 * texture_packs.txt). The player supplies every file: nothing is downloaded. A replacement is read and made when its
 * texture is (before the texture's first draw: it never swaps on screen). Setting linked_tex ("Linked game packs",
 * Games and mods > Mods, in Texture packs' panel), on by default.
 *
 * Aurora only: the headless build has no texture replacement (callers guard with TTYD_BACKEND_AURORA). */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the per-game folders' names (textures/<name>); 1 if name (any case) is one of them, which the TTYD pack list and
 * the loose textures folder leave alone */
int portLinkedTexReserved(const char* name);

/* Paper Mario 64: a sprite raster (CI4, w x h, its 16 big-endian palette entries pal) made into the GX RGBA8 texture
 * tex (texW x texH, the raster at its top left). data .. dataEnd is the sprite file (bounding the bytes a block
 * load's padded rows may read past the raster), its palettes at data + palettes[0 .. paletteCount - 1] (a pack
 * picture dumped with a palette the game made at run time is matched by its texture alone when none of these is
 * the pack's). A pack's picture for it is registered before tex is first drawn. */
void portLinkedTexPm64Offer(const uint8_t* raster, const uint8_t* data, const uint8_t* dataEnd, int w, int h,
                            const uint8_t* pal, const uint32_t* palettes, int paletteCount, const void* tex, int texW,
                            int texH);
/* 1 if a pack has a picture for that raster and palette (the sprite drawn from its plain texture, not smoothed) */
int portLinkedTexPm64Has(const uint8_t* raster, const uint8_t* data, const uint8_t* dataEnd, int w, int h,
                         const uint8_t* pal, const uint32_t* palettes, int paletteCount);

/* Sticker Star: a texture's level 0 as the 3DS holds it (guest, guestBytes; PICA format fmt, w x h) made into the GX
 * RGBA8 texels tex (w x h, its top row first) */
void portLinkedTexSsOffer(const uint8_t* guest, size_t guestBytes, int w, int h, int fmt, const void* tex);

/* Super Paper Mario: a texture palette (TPL) handed to the game. Aurora names its images as Dolphin does; a pack's
 * pictures for them are registered (only the linked game's own: a Wii pack's pictures of textures SPM shares with
 * TTYD stay out). With $TTYD_LINKEDTEX_DUMP each is written under its Dolphin name, the start of a pack */
void portLinkedTexSpmTpl(const uint8_t* tpl, size_t size);

#ifdef __cplusplus
}
/* the packs read again and registered (mods.cpp's applyTextures, after the textures folder's) */
void portLinkedTexApply();
#endif

#endif
