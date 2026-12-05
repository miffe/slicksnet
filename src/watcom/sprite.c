/*
 * sprite.c - sprite engine (original segment 2d1d).
 *
 * A table of Sprite records (g_sprites, slot 0 unused) drawn on the hidden Mode X page with
 * double buffering: every frame the background under each sprite is saved per page
 * (bg_save[g_sprite_page]), the sprites are drawn layer by layer, the pages are flipped and the
 * backgrounds saved two frames ago are restored. Positions are fixed point (*64).
 *
 * Pixel sprites (bg_size <= 0) draw the single colour frames[frame]; instead of a buffer,
 * bg_save[page] holds the saved pixel value as a far "pointer" 0000:00pp, 0000:0100 = nothing
 * saved.
 *
 * Sprite.active: >0 alive, 0 free, <0 dying (set to -active when the lifetime ends, then
 * counted down each frame: drawn once more at -6/-7, freed at -3 or -7).
 *
 * Note: the char fields are signed in the original (Borland); Open Watcom's plain char is
 * unsigned unless -j is used, so they are read through signed char casts here.
 */
#include "slicks.h"

#define MAX_SPRITE_IMAGES   100
#define MAX_SPRITE_FRAMES   20
#define POS_SHIFT           6           /* x_fp/y_fp = position * 64 */
#define DEPTH_MAP_WIDTH     320
#define PIXEL_NONE          0x100       /* bg_save value of a pixel sprite: nothing saved */
#define CULL_MARGIN         (-10)       /* image sprites further off the left/top are not drawn */

/* signed views of the Sprite char fields */
#define SPR_ACTIVE(sp)      ((signed char)(sp)->active)
#define SPR_FRAME(sp)       ((signed char)(sp)->frame)
#define SPR_LAYER(sp)       ((signed char)(sp)->layer)
#define SPR_ANIM_DELAY(sp)  ((signed char)(sp)->anim_delay)
#define CUR_PAGE            ((signed char)g_sprite_page)

/* pixel sprites keep the saved pixel in the bg_save pointer */
#define SAVED_PIXEL(p)          ((byte)FP_OFF(p))
#define SET_SAVED_PIXEL(p, v)   ((p) = (byte *)MK_FP(0, (v)))
#define HAS_SAVED_PIXEL(p)      (FP_SEG(p) != 0 || FP_OFF(p) != PIXEL_NONE)

/* ---- globals owned by this module --------------------------------------- */
uchar *g_sprite_remap_palette = NULL;   /* DS:2014 used by spriteio.c */
int g_sprite_capacity = 200;            /* DS:2216 */
int g_sprite_count = 1;                 /* DS:2218 */
int g_sprite_image_count = 0;           /* DS:221a */
int g_sprite_clip_height = 0;           /* DS:221c */
char g_sprite_page = 1;                 /* DS:221e */
char g_sprite_zmode = 0;                /* DS:221f */
char g_sprite_max_layer = 0;            /* DS:2220 */
char g_sprite_clip_logical = 0;         /* DS:2221 */
byte *g_sprite_depth_map = NULL;        /* DS:2222 */
Sprite *g_sprites = NULL;               /* DS:2226 */
byte *g_sprite_images[MAX_SPRITE_IMAGES]; /* DS:6dce */

/* current frame image of a sprite (frames[] indexed with the signed frame number) */
static byte *frame_image(Sprite *sp)
{
    return g_sprite_images[sp->frames[SPR_FRAME(sp)]];
}

/* 2d1d:0002  Set position, motion, animation, lifetime, depth, state and layer of a sprite. */
void sprite_set(int id, int x, int y, int vx, int vy, int ax, int ay, char anim_delay,
                byte frame, int lifetime, char depth, char active, char layer)
{
    Sprite *sp;

    if (id <= 0 || id >= g_sprite_capacity)
        return;
    sp = &g_sprites[id];
    sp->x_fp = x << POS_SHIFT;
    sp->y_fp = y << POS_SHIFT;
    sp->vx = vx;
    sp->vy = vy;
    sp->ax = ax;
    sp->ay = ay;
    sp->anim_delay = anim_delay;
    sp->lifetime = lifetime;
    if (frame >= sp->nframes)
        frame = sp->nframes - 1;
    sp->frame = frame;
    sp->image = frame_image(sp);
    sp->anim_timer = 0;
    sp->depth = depth;
    sp->active = active;
    sp->layer = layer;
}

/* 2d1d:00d3  Set up double buffering for the sprite engine (front page copied to the back). */
void sprite_init_screen(void)
{
    x_set_doublebuffer(200);
    copy_screen_page(g_x_visible_page_offs, g_x_hidden_page_offs);
    if (g_sprite_clip_height == 0)
        g_sprite_clip_height = g_x_logical_height;
}

/* 2d1d:00fa  Return the index of img in g_sprite_images, adding it if new (-1 if full). */
int sprite_register_image(void *img)
{
    int i;

    for (i = 0; i < g_sprite_image_count; i++) {
        if (g_sprite_images[i] == img)
            return i;
    }
    if (g_sprite_image_count >= MAX_SPRITE_IMAGES)
        return -1;
    g_sprite_images[g_sprite_image_count] = img;
    return g_sprite_image_count++;
}

/* 2d1d:0151  Allocate the sprite table on first use (fatal error if out of memory). */
void sprite_alloc_table(void)
{
    if (g_sprite_capacity == 0 || g_sprites != NULL)
        return;
    g_sprites = malloc((g_sprite_capacity + 1) * sizeof(Sprite));
    if (g_sprites == NULL) {
        g_sprite_capacity = 0;
        fatal_error("OoM [sprite#0]");
    }
}

/* 2d1d:018f  Create a sprite from a PBM image (first byte 0xFF = pixel sprite).
 * Returns the sprite id (0 if none could be created; if the background buffers cannot
 * be allocated the id is still returned, with the sprite left inactive). */
int sprite_create(byte *img)
{
    int id = 0;
    int i;
    int bg_size;
    Sprite *sp;

    sprite_alloc_table();
    if (g_sprite_capacity == 0)
        return id;
    /* reuse a free slot if there is one */
    for (i = 1; i < g_sprite_count; i++) {
        if (g_sprites[i].active == 0) {
            id = i;
            break;
        }
    }
    if (g_sprite_count >= g_sprite_capacity && id <= 0)
        return id;
    if (img == NULL)
        return id;
    if (id <= 0)
        id = g_sprite_count++;

    sprite_set(id, 100, 100, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1);
    sp = &g_sprites[id];
    sp->active = 1;
    sp->bg_save[0] = NULL;
    sp->bg_save[1] = NULL;
    sp->nframes = 1;
    sp->depth = 0;
    if (img[0] == 0xFF) {
        sp->bg_size = 0;            /* pixel sprite */
        return id;
    }

    sp->frames[0] = (byte)sprite_register_image(img);
    sp->image = g_sprite_images[sp->frames[0]];
    bg_size = img[0] * 4 * img[1] + 3;
    sp->bg_size = bg_size;
    sp->bg_save[0] = malloc(bg_size);
    if (sp->bg_save[0] != NULL) {
        sp->bg_save[0][0] = 0;
        sp->bg_save[1] = malloc(bg_size);
        if (sp->bg_save[1] != NULL) {
            sp->bg_save[1][0] = 0;
            return id;
        }
        free(sp->bg_save[0]);
    }
    sp->active = 0;
    return id;
}

/* 2d1d:037e  Create a single-pixel sprite of the given colour. */
int sprite_create_pixel(byte color)
{
    byte marker = 0xFF;
    int id;
    Sprite *sp;

    id = sprite_create(&marker);
    if (id > 0) {
        sp = &g_sprites[id];
        sp->frames[0] = color;
        sp->bg_save[0] = MK_FP(0, PIXEL_NONE);
        sp->bg_save[1] = MK_FP(0, PIXEL_NONE);
        sp->screen_x[0] = 320;
        sp->screen_x[1] = 320;
    }
    return id;
}

/* 2d1d:03d0  Append an animation frame image to a sprite, growing its background buffers
 * if needed. Returns 1 on success; 0 on failure (sprite deactivated if out of memory). */
bool sprite_add_frame(int id, void *img)
{
    int index;
    int size;
    byte *frame;
    Sprite *sp;

    if (id <= 0 || id >= g_sprite_count)
        return 0;
    sp = &g_sprites[id];
    if (sp->nframes >= MAX_SPRITE_FRAMES)
        return 0;
    index = sprite_register_image(img);
    if (index < 0)
        return 0;
    sp->frames[sp->nframes] = (byte)index;
    sp->nframes++;
    frame = g_sprite_images[index];
    size = frame[0] * frame[1] * 4 + 4;
    if (sp->bg_size < size) {
        sp->bg_size = size;
        free(sp->bg_save[0]);
        free(sp->bg_save[1]);
        sp->bg_save[0] = NULL;
        sp->bg_save[1] = NULL;
        sp->bg_save[0] = malloc(size);
        sp->bg_save[1] = malloc(size);
    }
    if (sp->bg_save[0] != NULL && sp->bg_save[1] != NULL) {
        sp->bg_save[0][0] = 0;
        sp->bg_save[1][0] = 0;
        return 1;
    }
    /* free whichever buffer was allocated (pointers are left as they are) */
    free(sp->bg_save[0] == NULL ? sp->bg_save[1] : sp->bg_save[0]);
    sp->active = 0;
    return 0;
}

/* 2d1d:05a1  Create an animated sprite from an array of nframes frame images.
 * Returns the sprite id or 0. */
int sprite_create_anim(void **frames, int nframes)
{
    int id;
    int i;

    id = sprite_create(frames[0]);
    if (id == 0)
        return 0;
    for (i = 1; i < nframes; i++) {
        if (!sprite_add_frame(id, frames[i]))
            return 0;
    }
    return id;
}

/* 2d1d:05ff  Append an already registered image (index into g_sprite_images) as a frame. */
void sprite_add_frame_index(int id, byte img_index)
{
    Sprite *sp;

    if (id <= 0 || id >= g_sprite_count)
        return;
    sp = &g_sprites[id];
    if (sp->nframes >= MAX_SPRITE_FRAMES)
        return;
    sp->frames[sp->nframes] = img_index;
    sp->nframes++;
}

/* 2d1d:0641  Free a sprite slot and its background buffers. */
void sprite_free(int id)
{
    Sprite *sp;

    if (id <= 0 || id >= g_sprite_capacity)
        return;
    sp = &g_sprites[id];
    if (sp->active == 0)
        return;
    sp->active = 0;
    sp->layer = 0;
    if (sp->bg_size != 0) {
        if (sp->bg_save[0] != NULL)
            free(sp->bg_save[0]);
        if (sp->bg_save[1] != NULL)
            free(sp->bg_save[1]);
    }
    sp->bg_save[0] = NULL;
    sp->bg_save[1] = NULL;
}

/* 2d1d:06e0  Free all sprites. */
void sprite_free_all(void)
{
    int id;

    for (id = 1; id < g_sprite_count; id++)
        sprite_free(id);
    g_sprite_count = 1;
}

/* 2d1d:06ff  Draw one sprite on the hidden page at its position for the current page.
 * depth 0 = plain masked blit; otherwise only where the depth map (or, without one, the
 * screen pixel) is <= depth. */
void sprite_draw(int id)
{
    Sprite *sp = &g_sprites[id];
    int page = CUR_PAGE;
    int x, y;

    if (sp->bg_size > 0) {
        x = sp->screen_x[page];
        y = sp->screen_y[page];
        if (sp->depth == 0)
            x_put_masked_pbm(x, y, sp->image, g_x_hidden_page_offs);
        else if (g_sprite_depth_map == NULL)
            x_put_masked_pbm_behind(x, y, sp->image, sp->depth, g_x_hidden_page_offs);
        else
            draw_sprite_zmasked(x, y, sp->image, sp->depth, g_sprite_depth_map,
                                g_sprite_zmode, g_x_hidden_page_offs);
        return;
    }

    /* pixel sprite */
    x = sp->screen_x[page];
    y = sp->screen_y[page];
    if (x < 0 || (uint)x >= g_x_logical_pixel_width || y < 0 || y >= g_sprite_clip_height)
        return;
    if (sp->depth != 0) {
        if (g_sprite_depth_map == NULL) {
            if (x_get_pix(x, y, g_x_hidden_page_offs) > sp->depth)
                return;
        } else if (g_sprite_zmode != 0) {
            if (g_sprite_depth_map[(uint)(x + y * DEPTH_MAP_WIDTH)] > sp->depth)
                return;
        } else {
            if (sprite_get_pixel(x, y, g_sprite_depth_map) > sp->depth)
                return;
        }
    }
    x_put_pix(x, y, sp->frames[SPR_FRAME(sp)], g_x_hidden_page_offs);
}

/* move, animate and age the active sprites (part 1 of sprites_update_and_draw) */
static void sprites_move(int page)
{
    int id;
    Sprite *sp;

    for (id = 1; id < g_sprite_count; id++) {
        sp = &g_sprites[id];
        if (SPR_ACTIVE(sp) <= 0)
            continue;
        if (sp->lifetime != 0) {
            sp->lifetime--;
            if (sp->lifetime <= 0) {
                /* a sprite only starts dying on page 1 */
                if (g_sprite_page == 0)
                    sp->lifetime = 1;
                else
                    sp->active = -SPR_ACTIVE(sp);
            }
        }
        if (SPR_ACTIVE(sp) <= 0)
            continue;
        sp->vx += sp->ax;
        sp->vy += sp->ay;
        sp->x_fp += sp->vx;
        sp->y_fp += sp->vy;
        sp->screen_x[page] = sp->x_fp >> POS_SHIFT;
        sp->screen_y[page] = sp->y_fp >> POS_SHIFT;
        if (sp->anim_timer > SPR_ANIM_DELAY(sp)) {
            sp->anim_timer = 0;
            sp->frame++;
            if (sp->bg_size > 0)
                sp->image = frame_image(sp);
        }
        if ((byte)sp->frame >= sp->nframes) {   /* unsigned compare like the original */
            sp->frame = 0;
            if (sp->bg_size > 0)
                sp->image = frame_image(sp);
        }
        if (sp->anim_delay != 0)
            sp->anim_timer++;
    }
}

/* 2d1d:091e  Per-frame sprite update: move/animate (unless no_flip > 0), save the
 * backgrounds, draw all layers, flip (no_flip == 0) or just swap the page offsets, restore the
 * backgrounds saved on the new hidden page and advance dying sprites. */
void sprites_update_and_draw(char no_flip)
{
    int id;
    int page;
    signed char layer;
    uint tmp;
    int x, y;
    Sprite *sp;

    if ((signed char)no_flip <= 0)
        sprites_move(CUR_PAGE);

    /* save the background under every active sprite */
    for (id = 1; id < g_sprite_count; id++) {
        sp = &g_sprites[id];
        if (SPR_ACTIVE(sp) <= 0)
            continue;
        page = CUR_PAGE;
        if (sp->bg_size > 0)
            x_get_pbm(sp->screen_x[page], sp->screen_y[page], sp->image[0] << 2, sp->image[1],
                      sp->bg_save[page], g_x_hidden_page_offs);
        else
            SET_SAVED_PIXEL(sp->bg_save[page],
                            x_get_pix(sp->screen_x[page], sp->screen_y[page], g_x_hidden_page_offs));
    }

    g_sprite_max_layer = 0;
    for (id = 1; id < g_sprite_count; id++) {
        sp = &g_sprites[id];
        if (sp->active != 0 && SPR_LAYER(sp) > (signed char)g_sprite_max_layer)
            g_sprite_max_layer = sp->layer;
    }

    /* draw layer by layer; image sprites only if roughly on screen */
    for (layer = 0; layer <= (signed char)g_sprite_max_layer; layer++) {
        for (id = 1; id < g_sprite_count; id++) {
            sp = &g_sprites[id];
            if (SPR_ACTIVE(sp) <= 0 || SPR_LAYER(sp) != layer)
                continue;
            if (sp->bg_size > 0) {
                page = CUR_PAGE;
                x = sp->screen_x[page];
                y = sp->screen_y[page];
                if (g_sprite_clip_logical != 0) {
                    if (x + (sp->image[0] << 2) < CULL_MARGIN
                        || (uint)x > g_x_logical_pixel_width
                        || y + sp->image[1] < CULL_MARGIN
                        || (uint)y > g_x_logical_height)
                        continue;
                } else {
                    if (x + (sp->image[0] << 2) < CULL_MARGIN
                        || (uint)x > (uint)g_x_phys_pixel_width
                        || y + sp->image[1] < CULL_MARGIN
                        || (uint)y > (uint)g_x_phys_height)
                        continue;
                }
            }
            sprite_draw(id);
        }
    }

    if (no_flip == 0) {
        x_page_flip(0, 0);
    } else {
        tmp = g_x_visible_page_offs;
        g_x_visible_page_offs = g_x_hidden_page_offs;
        g_x_hidden_page_offs = tmp;
    }
    g_sprite_page = 1 - g_sprite_page;

    /* restore the backgrounds saved on the (new) hidden page */
    for (id = 1; id < g_sprite_count; id++) {
        sp = &g_sprites[id];
        if (sp->active == 0 || SPR_ACTIVE(sp) <= -5)
            continue;
        page = CUR_PAGE;
        if (sp->bg_size > 0) {
            if (sp->bg_save[page][0] != 0) {
                x_put_pbm(sp->screen_x[page], sp->screen_y[page], sp->bg_save[page],
                          g_x_hidden_page_offs);
                sp->bg_save[page][0] = 0;
            }
        } else if (HAS_SAVED_PIXEL(sp->bg_save[page])) {
            x = sp->screen_x[page];
            y = sp->screen_y[page];
            if (x >= 0 && (uint)x < g_x_logical_pixel_width && y >= 0 && y < g_sprite_clip_height)
                x_put_pix(x, y, SAVED_PIXEL(sp->bg_save[page]), g_x_hidden_page_offs);
            sp->bg_save[page] = MK_FP(0, PIXEL_NONE);
        }
    }

    /* dying sprites: drawn once more at -6/-7, freed at -3 or -7 */
    for (id = 1; id < g_sprite_count; id++) {
        sp = &g_sprites[id];
        if (SPR_ACTIVE(sp) >= 0)
            continue;
        sp->active--;
        if (SPR_ACTIVE(sp) == -6 || SPR_ACTIVE(sp) == -7)
            sprite_draw(id);
        if (SPR_ACTIVE(sp) == -7 || SPR_ACTIVE(sp) == -3)
            sprite_free(id);
        else if (SPR_ACTIVE(sp) == -4)
            sp->active = -3;
    }
}
