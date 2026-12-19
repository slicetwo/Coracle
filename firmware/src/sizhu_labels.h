/* SPDX-License-Identifier: GPL-3.0-only
 * ((Coracle 1.4.6) SiZhu's labels in English, for Coracle's font: the instruments' names (sz_zh, the INST knob and the
 * rows), the techniques on E5..E8 (SZ_TX_*), and the two names an instrument's last knob gives at its ends (the dizi's
 * bangdi / qudi, the ruan's zhongruan / daruan). SiZhu (github.com/du-song/fm1-sizhu, sz0051) shows them in Chinese */
#define SZ_TX_YAO "SHAKE"       /* 摇指 finger tremolo */
#define SZ_TX_LUN "ROLL"        /* 轮指 */
#define SZ_TX_FAN "HARMONIC"    /* 泛音 */
#define SZ_TX_HUA "SLIDE"       /* 滑音 */
#define SZ_TX_ROU "VIBRATO"     /* 揉弦 */
#define SZ_TX_SAO "STRUM"       /* 扫弦 */
#define SZ_TX_CHAN "TRILL"      /* 颤音 */
#define SZ_TX_TREM "TREMOLO"    /* 震音 */
#define SZ_TX_QI "AIR VIB"      /* 气震音 breath vibrato */
#define SZ_TX_GUA "GLISS"       /* 刮奏 */
#define SZ_TX_YIN "WAVER"       /* 吟猱 */
#define SZ_TX_AN "PRESS"        /* 按弦 */
#define SZ_TX_JIAO "TWIST"      /* 绞弦 */
#define SZ_TX_MEN "MUTE"        /* 闷音 */
#define SZ_TX_QIN "BODY"        /* 琴型 */
#define SZ_TX_GUN "ROLL"        /* 滚奏 */
#define SZ_TX_TAN "PICK"        /* 弹挑 */
#define SZ_TX_LUNY "ROLLS"      /* 轮音 */
#define SZ_TX_ZHU "QUIVER"      /* 颤竹 */
#define SZ_TX_FZ "REVERSE"      /* 反竹 */
#define SZ_TX_ZHI "DAMP"        /* 止音 */
#define SZ_TX_BO "PLUCK"        /* 拨弦 */
#define SZ_TX_GONG "BOW TREM"   /* 颤弓 */
#define SZ_TX_YA "PRESSURE"     /* 弓压 */
#define SZ_TX_TU "TONGUE"       /* 吐音 */
#define SZ_TX_SHE "FLUTTER"     /* 花舌 */
#define SZ_TX_DI "FLUTE"        /* 笛型 */
#define SZ_TX_AIR "BREATH"      /* 气声 */
#define SZ_TX_FU "DRONE"        /* 副管 */
#define SZ_TX_HE "CHORD"        /* 和音 */
#define SZ_TX_BIAN "RIM"        /* 鼓边 */
#define SZ_TX_LI "FORCE"        /* 击力 */
#define SZ_TX_DIAN "SPOT"       /* 击点 */
#define SZ_TX_BANG "BANGDI"     /* 梆笛 */
#define SZ_TX_QU "QUDI"         /* 曲笛 */
#define SZ_TX_ZHONG "ZHONGRUAN" /* 中阮 */
#define SZ_TX_DA "DARUAN"       /* 大阮 */
/* (the INST knob's values: 7 characters at most, params.c param_format; the presets keep the full names) */
static const char *const sz_zh[] = {
    "GUZHENG", "ERHU", "DIZI", "KIT", "GUQIN", "PIPA", "RUAN", "LIUQIN",
    "SANXIAN", "YUEQIN", "KONGHOU", "YANGQIN", "BELLS", "CHIMES", "GAOHU", "ZHONGHU",
    "BANHU", "JINGHU", "XIAO", "DONGDI", "XUN", "PAIXIAO", "SHENG", "SUONA",
    "GUANZI", "HULUSI", "BAWU", "DAGU", "BANGU", "MUYU", "GONG", "CYMBAL",
    "DUXIAN", "BRAWAP", "BILI", "BSHENG", "PENGLNG", "BANGZI", "PAIGU", "MORIN",
    "ZHUIHU", "LUSHENG", "TANGGU", "XIAOLUO", "SHOUGU", "YUNLUO", "DAHU", "RAWAP",
    "YEHU", "ERXIAN", "XIAOBO", "ASHENG",
};
/* the full names, for the rows that have the room */
static const struct { uint8_t slot; const char *name; } sz_wide[] = {
    {3, "PERC KIT"}, {12, "BIANZHONG"}, {13, "BIANQING"}, {30, "DALUO"},
};
