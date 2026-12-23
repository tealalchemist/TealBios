// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>
#include <ee/hw/addresses.h>

enum
{
    GS_PMODE = EE_GS_BASE + 0x0000,
    GS_SMODE1 = EE_GS_BASE + 0x0010,
    GS_SMODE2 = EE_GS_BASE + 0x0020,
    GS_SRFSH = EE_GS_BASE + 0x0030,
    GS_SYNCH1 = EE_GS_BASE + 0x0040,
    GS_SYNCH2 = EE_GS_BASE + 0x0050,
    GS_SYNCV = EE_GS_BASE + 0x0060,
    GS_DISPFB1 = EE_GS_BASE + 0x0070,
    GS_DISPLAY1 = EE_GS_BASE + 0x0080,
    GS_DISPFB2 = EE_GS_BASE + 0x0090,
    GS_DISPLAY2 = EE_GS_BASE + 0x00a0,
    GS_BGCOLOR = EE_GS_BASE + 0x00e0,
    GS_CSR = EE_GS_CSR_BASE + 0x0000,
    GS_IMR = EE_GS_CSR_BASE + 0x0010,
    GS_BUSDIR = EE_GS_CSR_BASE + 0x0040,
    GS_SIGLBLID = EE_GS_CSR_BASE + 0x0080
};

enum gs_register
{
    GS_REG_PRIM = 0x00,
    GS_REG_RGBAQ = 0x01,
    GS_REG_ST = 0x02,
    GS_REG_UV = 0x03,
    GS_REG_XYZF2 = 0x04,
    GS_REG_XYZ2 = 0x05,
    GS_REG_TEX0_1 = 0x06,
    GS_REG_TEX0_2 = 0x07,
    GS_REG_CLAMP_1 = 0x08,
    GS_REG_CLAMP_2 = 0x09,
    GS_REG_FOG = 0x0a,
    GS_REG_XYZF3 = 0x0c,
    GS_REG_XYZ3 = 0x0d,
    GS_REG_TEX1_1 = 0x14,
    GS_REG_TEX1_2 = 0x15,
    GS_REG_TEX2_1 = 0x16,
    GS_REG_TEX2_2 = 0x17,
    GS_REG_XYOFFSET_1 = 0x18,
    GS_REG_XYOFFSET_2 = 0x19,
    GS_REG_PRMODECONT = 0x1a,
    GS_REG_PRMODE = 0x1b,
    GS_REG_TEXCLUT = 0x1c,
    GS_REG_SCANMSK = 0x22,
    GS_REG_MIPTBP1_1 = 0x34,
    GS_REG_MIPTBP1_2 = 0x35,
    GS_REG_MIPTBP2_1 = 0x36,
    GS_REG_MIPTBP2_2 = 0x37,
    GS_REG_TEXA = 0x3b,
    GS_REG_FOGCOL = 0x3d,
    GS_REG_TEXFLUSH = 0x3f,
    GS_REG_SCISSOR_1 = 0x40,
    GS_REG_SCISSOR_2 = 0x41,
    GS_REG_ALPHA_1 = 0x42,
    GS_REG_ALPHA_2 = 0x43,
    GS_REG_DIMX = 0x44,
    GS_REG_DTHE = 0x45,
    GS_REG_COLCLAMP = 0x46,
    GS_REG_TEST_1 = 0x47,
    GS_REG_TEST_2 = 0x48,
    GS_REG_PABE = 0x49,
    GS_REG_FBA_1 = 0x4a,
    GS_REG_FBA_2 = 0x4b,
    GS_REG_FRAME_1 = 0x4c,
    GS_REG_FRAME_2 = 0x4d,
    GS_REG_ZBUF_1 = 0x4e,
    GS_REG_ZBUF_2 = 0x4f,
    GS_REG_BITBLTBUF = 0x50,
    GS_REG_TRXPOS = 0x51,
    GS_REG_TRXREG = 0x52,
    GS_REG_TRXDIR = 0x53,
    GS_REG_HWREG = 0x54,
    GS_REG_SIGNAL = 0x60,
    GS_REG_FINISH = 0x61,
    GS_REG_LABEL = 0x62
};

enum gs_primitive
{
    GS_PRIMITIVE_POINT = 0,
    GS_PRIMITIVE_LINE = 1,
    GS_PRIMITIVE_LINE_STRIP = 2,
    GS_PRIMITIVE_TRIANGLE = 3,
    GS_PRIMITIVE_TRIANGLE_STRIP = 4,
    GS_PRIMITIVE_TRIANGLE_FAN = 5,
    GS_PRIMITIVE_SPRITE = 6
};

enum gs_pixel_format
{
    GS_PSMCT32 = 0x00,
    GS_PSMCT24 = 0x01,
    GS_PSMCT16 = 0x02,
    GS_PSMCT16S = 0x0a,
    GS_PSMT8 = 0x13,
    GS_PSMT4 = 0x14,
    GS_PSMT8H = 0x1b,
    GS_PSMT4HL = 0x24,
    GS_PSMT4HH = 0x2c,
    GS_PSMZ32 = 0x30,
    GS_PSMZ24 = 0x31,
    GS_PSMZ16 = 0x32,
    GS_PSMZ16S = 0x3a
};

enum
{
    GS_CSR_SIGNAL = 1u << 0,
    GS_CSR_FINISH = 1u << 1,
    GS_CSR_HSYNC = 1u << 2,
    GS_CSR_VSYNC = 1u << 3,
    GS_CSR_FLUSH = 1u << 8,
    GS_CSR_RESET = 1u << 9,
    GS_CSR_REVISION_SHIFT = 16,
    GS_CSR_REVISION_MASK = 0xff
};

// FRAME and ZBUF give a buffer's base in 8 KB pages and FRAME its width in
// units of 64 pixels.
#define GS_FRAMEBUFFER_PAGE_BYTES 8192
#define GS_FRAMEBUFFER_WIDTH_PIXELS 64

// Primitive coordinates and fixed UVs are 12.4 fixed point.
#define GS_FIXED_SHIFT 4
#define GS_FIXED_ONE (1 << GS_FIXED_SHIFT)
// Adding half a texel samples at the texel's center.
#define GS_TEXEL_CENTER (GS_FIXED_ONE / 2)
#define GS_FIXED(value) ((value) * GS_FIXED_ONE)
// The middle of the 4096-pixel primitive coordinate space.
#define GS_PRIMITIVE_CENTER 2048

#define GS_CSR_REVISION(csr) (((csr) >> GS_CSR_REVISION_SHIFT) & GS_CSR_REVISION_MASK)

#define GS_SMODE1_PRST  (1ull << 16)
#define GS_SMODE1_SINT  (1ull << 17)
#define GS_SMODE1_GCONT (1ull << 25)
#define GS_SMODE1_VHP   (1ull << 36)
// Named by position: PCSX2 treats bits 37-63 as padding.
#define GS_SMODE1_BIT37 (1ull << 37)

#define GS_SMODE2_INT        1ull
#define GS_SMODE2_FFMD_SHIFT 1

#define GS_SYNCV_VFP 0x3ffull

typedef union gs_pmode
{
    u64 value;
    struct
    {
        u64 en1 : 1, en2 : 1, crtmd : 3, mmod : 1, amod : 1, slbg : 1;
        u64 alp : 8, reserved : 48;
    };
} gs_pmode;

typedef union gs_smode2
{
    u64 value;
    struct
    {
        u64 interlace : 1, ffmd : 1, dpms : 2, reserved : 60;
    };
} gs_smode2;

typedef union gs_dispfb
{
    u64 value;
    struct
    {
        u64 fbp : 9, fbw : 6, psm : 5, reserved0 : 12;
        u64 dbx : 11, dby : 11, reserved1 : 10;
    };
} gs_dispfb;

typedef union gs_display
{
    u64 value;
    struct
    {
        u64 dx : 12, dy : 11, magh : 4, magv : 2, reserved0 : 3;
        u64 dw : 12, dh : 11, reserved1 : 9;
    };
} gs_display;

typedef union gs_bgcolor
{
    u64 value;
    struct
    {
        u64 red : 8, green : 8, blue : 8, reserved : 40;
    };
} gs_bgcolor;

typedef union gs_texa
{
    u64 value;
    struct
    {
        u64 ta0 : 8, reserved0 : 7, aem : 1, reserved1 : 16;
        u64 ta1 : 8, reserved2 : 24;
    };
} gs_texa;

typedef union gs_prmodecont
{
    u64 value;
    struct
    {
        u64 use_prim : 1, reserved : 63;
    };
} gs_prmodecont;

typedef union gs_colclamp
{
    u64 value;
    struct
    {
        u64 enabled : 1, reserved : 63;
    };
} gs_colclamp;

typedef union gs_prim
{
    u64 value;
    struct
    {
        u64 primitive : 3, gouraud : 1, textured : 1, fog : 1;
        u64 alpha_blend : 1, antialias : 1, fixed_uv : 1, context : 1;
        u64 fixed_fragment : 1, reserved : 53;
    };
} gs_prim;

typedef union gs_rgbaq
{
    u64 value;
    struct
    {
        u32 red : 8, green : 8, blue : 8, alpha : 8;
        float q;
    };
} gs_rgbaq;

typedef union gs_uv
{
    u64 value;
    struct
    {
        u64 u : 14, reserved0 : 2, v : 14, reserved1 : 34;
    };
} gs_uv;

typedef union gs_xyz
{
    u64 value;
    struct
    {
        u64 x : 16, y : 16, z : 32;
    };
} gs_xyz;

// A vertex with its fog coefficient: 255 is unfogged, 0 is all fog colour.
typedef union gs_xyzf
{
    u64 value;
    struct
    {
        u64 x : 16, y : 16, z : 24, f : 8;
    };
} gs_xyzf;

typedef union gs_fogcol
{
    u64 value;
    struct
    {
        u64 red : 8, green : 8, blue : 8, reserved : 40;
    };
} gs_fogcol;

typedef union gs_xyoffset
{
    u64 value;
    struct
    {
        u64 x : 16, reserved0 : 16, y : 16, reserved1 : 16;
    };
} gs_xyoffset;

typedef union gs_scissor
{
    u64 value;
    struct
    {
        u64 x0 : 11, reserved0 : 5, x1 : 11, reserved1 : 5;
        u64 y0 : 11, reserved2 : 5, y1 : 11, reserved3 : 5;
    };
} gs_scissor;

typedef union gs_frame
{
    u64 value;
    struct
    {
        u64 fbp : 9, reserved0 : 7, fbw : 6, reserved1 : 2;
        u64 psm : 6, reserved2 : 2, fbmsk : 32;
    };
} gs_frame;

typedef union gs_zbuf
{
    u64 value;
    struct
    {
        u64 zbp : 9, reserved0 : 15, psm : 4, reserved1 : 4;
        u64 zmsk : 1, reserved2 : 31;
    };
} gs_zbuf;

// gs_test.ztst: which pixels pass the depth test.
enum gs_depth_test
{
    GS_DEPTH_TEST_NEVER = 0,
    GS_DEPTH_TEST_ALWAYS = 1,
    GS_DEPTH_TEST_GREATER_EQUAL = 2,
    GS_DEPTH_TEST_GREATER = 3,
};

typedef union gs_test
{
    u64 value;
    struct
    {
        u64 ate : 1, atst : 3, aref : 8, afail : 2, date : 1, datm : 1;
        u64 zte : 1, ztst : 2, reserved : 45;
    };
} gs_test;

typedef union gs_alpha
{
    u64 value;
    struct
    {
        u64 a : 2, b : 2, c : 2, d : 2, reserved0 : 24;
        u64 fix : 8, reserved1 : 24;
    };
} gs_alpha;

typedef union gs_tex0
{
    u64 value;
    struct
    {
        u64 tbp0 : 14, tbw : 6, psm : 6, tw : 4, th : 4;
        u64 tcc : 1, tfx : 2, cbp : 14, cpsm : 4, csm : 1;
        u64 csa : 5, cld : 3;
    };
} gs_tex0;

typedef union gs_tex1
{
    u64 value;
    struct
    {
        u64 lcm : 1, reserved0 : 1, mxl : 3, mmag : 1, mmin : 3;
        u64 mtba : 1, reserved1 : 9, l : 2, reserved2 : 11;
        u64 k : 12, reserved3 : 20;
    };
} gs_tex1;

typedef union gs_clamp
{
    u64 value;
    struct
    {
        u64 wms : 2, wmt : 2, minu : 10, maxu : 10;
        u64 minv : 10, maxv : 10, reserved : 20;
    };
} gs_clamp;

typedef union gs_bitbltbuf
{
    u64 value;
    struct
    {
        u64 sbp : 14, reserved0 : 2, sbw : 6, reserved1 : 2, spsm : 6;
        u64 reserved2 : 2, dbp : 14, reserved3 : 2, dbw : 6;
        u64 reserved4 : 2, dpsm : 6;
    };
} gs_bitbltbuf;

typedef union gs_trxpos
{
    u64 value;
    struct
    {
        u64 ssax : 11, reserved0 : 5, ssay : 11, reserved1 : 5;
        u64 dsax : 11, reserved2 : 5, dsay : 11, dir : 2, reserved3 : 3;
    };
} gs_trxpos;

typedef union gs_trxreg
{
    u64 value;
    struct
    {
        u64 width : 12, reserved0 : 20, height : 12, reserved1 : 20;
    };
} gs_trxreg;

typedef union gs_trxdir
{
    u64 value;
    struct
    {
        u64 direction : 2, reserved : 62;
    };
} gs_trxdir;

#define GS_ASSERT_REGISTER(type) \
    STATIC_ASSERT(sizeof(type) == sizeof(u64), #type " size changed")

GS_ASSERT_REGISTER(gs_pmode);
GS_ASSERT_REGISTER(gs_smode2);
GS_ASSERT_REGISTER(gs_dispfb);
GS_ASSERT_REGISTER(gs_display);
GS_ASSERT_REGISTER(gs_bgcolor);
GS_ASSERT_REGISTER(gs_texa);
GS_ASSERT_REGISTER(gs_prmodecont);
GS_ASSERT_REGISTER(gs_colclamp);
GS_ASSERT_REGISTER(gs_prim);
GS_ASSERT_REGISTER(gs_rgbaq);
GS_ASSERT_REGISTER(gs_uv);
GS_ASSERT_REGISTER(gs_xyz);
GS_ASSERT_REGISTER(gs_xyoffset);
GS_ASSERT_REGISTER(gs_scissor);
GS_ASSERT_REGISTER(gs_frame);
GS_ASSERT_REGISTER(gs_zbuf);
GS_ASSERT_REGISTER(gs_test);
GS_ASSERT_REGISTER(gs_alpha);
GS_ASSERT_REGISTER(gs_tex0);
GS_ASSERT_REGISTER(gs_tex1);
GS_ASSERT_REGISTER(gs_clamp);
GS_ASSERT_REGISTER(gs_bitbltbuf);
GS_ASSERT_REGISTER(gs_trxpos);
GS_ASSERT_REGISTER(gs_trxreg);
GS_ASSERT_REGISTER(gs_trxdir);

#undef GS_ASSERT_REGISTER
