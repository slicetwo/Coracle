/* SPDX-License-Identifier: GPL-3.0-only
 * ((Coracle 1.4.6) from SiZhu (github.com/du-song/fm1-sizhu, branch sz0051, SZ51), its engine as it is but for
 * its voices' memory (sz_slot), its descriptors' field order (Coracle's param_desc_t) and its labels in English
 * (sizhu_labels.h).
 * SiZhu. Five registers of synthetic harmonic spectra, interpolated between
 * soft and bright excitation. Separate inharmonic modes for struck bodies.
 * Phase Q32, signal Q15, exponential envelopes updated at FS / CTL.
 */
#include "sizhu_waves.h"
enum { SZ_PICK, SZ_BOW, SZ_AIR, SZ_REED, SZ_HIT, SZ_KIT };
#include "sizhu_labels.h"
/* The preset, INST and model orders coincide. The first 19 sounds
 * keep their slots. Gestures are parameters, never instrument IDs. */
enum { SZ_DUXIAN=32, SZ_RAWAP, SZ_BILI, SZ_BASS_SHENG, SZ_PENGLING, SZ_BANGZI,
       SZ_PAIGU, SZ_MATOU, SZ_ZHUI, SZ_LUSHENG, SZ_TANGGU, SZ_XIAOLUO, SZ_SHOUGU,
       SZ_YUNLUO, SZ_DAHU, SZ_MINRAWAP, SZ_YEHU, SZ_ERXIAN, SZ_XIAOBO, SZ_ZHONGSHENG };
typedef struct {
    uint8_t kind, rate, edge, band, spread;
    int8_t scoop;
} sz_body;
/* Vibrato in tenths of Hz, transient noise, noise band, detuning in
 * 1/16384, signed attack pitch excursion in approx. cents. */
static const sz_body sz_bodies[] = {
    {SZ_PICK,52,66,42,19,12}, {SZ_BOW,56,44,56,0,-46},
    {SZ_AIR,61,44,83,0,-23}, {SZ_KIT,0,0,0,0,0},
    {SZ_PICK,44,38,22,13,6}, {SZ_PICK,63,104,81,12,21},
    {SZ_PICK,47,64,33,11,12}, {SZ_PICK,68,100,93,16,15},
    {SZ_PICK,49,97,48,9,26}, {SZ_PICK,56,80,65,11,13},
    {SZ_PICK,48,29,30,15,7}, {SZ_PICK,56,85,69,43,5},
    {SZ_HIT,50,57,86,0,0}, {SZ_HIT,50,87,109,0,0},
    {SZ_BOW,65,48,75,0,-38}, {SZ_BOW,47,51,36,0,-42},
    {SZ_BOW,58,72,85,0,-37}, {SZ_BOW,69,56,72,0,-55},
    {SZ_AIR,45,67,46,0,-18}, {SZ_AIR,53,62,76,0,-15},
    {SZ_AIR,38,27,30,0,-27}, {SZ_AIR,55,90,74,0,-41},
    {SZ_REED,46,18,32,0,-8}, {SZ_REED,64,56,94,0,-74},
    {SZ_REED,52,38,68,0,-39}, {SZ_REED,51,24,37,0,-18},
    {SZ_REED,57,32,43,0,-20}, {SZ_HIT,50,253,38,0,0},
    {SZ_HIT,50,117,91,0,0}, {SZ_HIT,50,92,105,0,0},
    {SZ_HIT,50,39,115,0,0}, {SZ_HIT,50,127,87,0,0},
    {SZ_PICK,48,31,49,5,1}, {SZ_PICK,53,101,52,26,18},
    {SZ_REED,64,75,66,0,-29}, {SZ_REED,44,52,31,0,-13},
    {SZ_HIT,51,105,146,0,0}, {SZ_HIT,51,167,103,0,0},
    {SZ_HIT,51,90,43,0,0},
    {SZ_BOW,43,62,31,0,-18}, {SZ_BOW,62,52,48,0,-78},
    {SZ_REED,42,22,45,0,-9}, {SZ_HIT,50,142,61,0,0},
    {SZ_HIT,50,96,160,0,0}, {SZ_HIT,51,171,95,0,0},
    {SZ_HIT,50,70,128,0,0}, {SZ_BOW,44,55,28,0,-30},
    {SZ_PICK,58,104,74,22,16}, {SZ_BOW,52,40,44,0,-40},
    {SZ_BOW,62,66,92,0,-45}, {SZ_HIT,50,120,108,0,0},
    {SZ_REED,45,34,38,0,-10}
};
_Static_assert(NELEM(sz_index)==NELEM(sz_bodies)+3,"cycle map");

typedef struct {
    uint32_t phase[8], lfo, slow, age, rng, clock;
    int32_t level[8], burst, bright, drift, lp, bp, hiss, smooth, last;
    uint8_t id, zone, technique, strike, fade;
} sz_voice;
/* ((Coracle 1.4.6) the voices' state in the part's engine area (engines.c eng_mem_t, eng_lite_t: szv) */
static void *eng_part(const track_t *t);
static sz_voice *sz_slot(track_t *t, voice_t *v)
{
    return (sz_voice *)eng_part(t) + (v-t->v);
}
static void sz_start(track_t *t, voice_t *v)
{
    sz_slot(t,v)->id = 255;
}

static inline int sz_read(const int8_t *wave, uint32_t phase, unsigned half)
{
    phase>>=half;
    unsigned k=phase>>25;
    int a=wave[k], f=(phase>>17)&255;
    return a*256+(wave[k+1]-a)*f;
}

/* Each row is a group of modes, with frequency ratios Q10 and relative
 * strike weights. Metal has closely spaced pairs and a long wash. */
typedef struct {
    uint16_t ratio[8]; /* Q10, except fixed body slots 6 and 7 in Hz */
    uint8_t amp[8];
    uint16_t decay, slope;
} sz_modes;
static const sz_modes sz_struck[] = {
    /* Bianzhong: anchor the first three modes to replica a-4
     * (1099, 1376, 2851 Hz). Other modes add a short metallic onset. */
    {{1024,1282,2656,3096,4094,5303,5890,6239},{118,20,50,58,40,24,17,12},61,97},
    /* Stone, with a close high pair and a harder initial edge. */
    {{1024,1874,2464,3673,3630,4742,6894,8502},{82,86,106,67,32,18,10,5},94,44},
    /* Dagu, bangu, muyu. The upper two slots are contact/body modes in Hz. */
    {{1020,2166,3127,4174,1895,5016,1070,1710},{95,66,28,36,30,37,21,13},424,83},
    {{1096,1877,1804,1184,1001,2004,1910,3420},{83,41,38,30,20,27,32,33},990,20},
    {{1024,906,982,1102,2018,2629,1318,2870},{108,36,39,16,14,10,11,5},1060,64},
    /* Large gong. Unbent plate doublets above the falling boss. */
    {{1024,2042,3200,3241,3951,7098,10089,16460},{91,64,65,33,40,28,23,9},58,12},
    /* Cymbal, tanggu and small gong. */
    {{4629,7697,5874,5216,4562,11023,1024,14931},{40,26,22,18,36,28,29,23},98,15},
    {{1024,1211,1709,2640,2201,3340,974,1271},{81,51,52,43,37,26,49,24},554,116},
    /* Small gong. Let the upper plate settle before the central pitch. */
    {{1024,2048,4020,4730,2480,3000,5440,8950},{22,16,28,38,75,43,46,36},114,35},
    /* Pengling, bangzi, paigu and shougu. */
    {{1024,1045,2822,2852,5124,5164,3072,5097},{34,22,71,62,127,92,21,40},134,65},
    {{1024,1194,866,1002,965,908,2390,3620},{96,70,46,29,34,29,38,13},1510,118},
    {{1024,1612,712,2375,3180,3536,1154,1840},{119,37,35,36,17,14,19,10},395,93},
    {{1024,581,1242,1448,878,1106,1072,1674},{85,75,62,45,55,29,37,25},450,58},
    /* Yunluo. No recording was available. The modes are closer together
     * than those of a clamped round plate, which gives a darker ring.
     * This set was selected in a listening comparison. */
    {{1024,1334,1720,2285,2756,3367,3968,4462},{124,26,30,34,24,22,16,12},120,42},
    /* Small cymbals, a higher and thinner set of plate modes. */
    {{5595,8022,6489,5748,5680,11814,1607,16130},{40,24,30,22,34,36,16,26},92,13}
};
static inline int sz_fall(int x, int rate)
{
    return x-((x*rate+65535)>>16);
}

/* Glide from a lower pitch into the played note. Smooth endpoints.
 * Offsets are fractions of phase increment in units of 1/16384. */
static int sz_curve(uint32_t age, int duration, int depth, int shape)
{
    if ((int)age>=duration) return 0;
    int t=256-(int)age*256/duration;
    /* Keep the endpoints and halfway point. On narrow guqin
     * slides the stopped finger lingers in the middle. */
    t+=((t-128)*t*(256-t)*shape+1048576)>>21;
    return -(depth*((t*t*(768-2*t))>>16)>>8);
}

static int sz_slide(uint32_t age, int duration, int depth)
{
    return sz_curve(age,duration,depth,0);
}

static __attribute__((noinline)) int sz_attack(sz_voice *s,unsigned id,int tone)
{
    if (id==11 && tone) return (osc_sine(s->lfo*4u)*tone)>>15;
    return 0;
}

/* Guqin: the last quarter of stopped pressure shortens the shift.
 * Capture at contact so turning the knob cannot pull an ongoing
 * slide backwards. Use one clock for the pitch and finger noise. */
static inline int sz_qin_time(const sz_voice *s, int pos)
{
    int span=4608+pos*72;
    return span-((span*(int)s->strike*3)>>7);
}

/* Once per control block. Keep the pitch calculations separate from
 * the oscillator loop, where the register pressure is highest. */
static __attribute__((noinline)) int sz_gesture_pitch(const sz_voice *s,
    unsigned id, int qin_slide, int depth, int pos, int lfo)
{
    int bend=0;
    if (id==4 && qin_slide) {
        /* Pluck, then move the stopped string, with a short finger scrape. */
        bend+=sz_curve(s->age>2304?s->age-2304:0,sz_qin_time(s,pos),(1802*qin_slide)>>7,qin_slide<64 ? ((qin_slide-64)*3)>>2 : 0);
    }
    if ((sz_bodies[id].kind==SZ_BOW && id!=SZ_MATOU) || id==8 || id==9 || id==18 || id==19 || id==20 || id==23 || id==24 || id==33 || id==34 || id==SZ_MINRAWAP) bend+=sz_slide(s->age,2880+pos*54,(2628*depth)>>7);
    if (id==25 && depth) {
        /* A finger trill opens the next hole. Brief transitions avoid clicks. */
        int open=clamp((-lfo+2400)>>4,0,256);
        bend+=((open*clamp(((int)s->age-3660)>>2,0,256)*depth)>>12);
    }

    if (id==SZ_DUXIAN && qin_slide) bend+=sz_slide(s->age,10400,(2390*qin_slide)>>7);
    /* Membrane tension relaxes at a different rate on each drum. */
    if (id==SZ_TANGGU) bend+=(s->burst>>4)+(s->bright>>5);
    if (id==SZ_PAIGU) bend+=(s->burst>>6)+(s->bright>>7);
    if (id==SZ_SHOUGU) bend+=s->burst>>5;
    if (id==27) bend+=(s->burst>>4)+(s->bright>>5);
    if (id==28) bend+=(s->burst>>7)-300;
    return bend;
}

/* Guqin uses the same voice storage and original attack tables. Their
 * fundamentals all start at phase zero. H2 starts at a register-dependent
 * phase; preserve it during the handoff to the lightly stretched string.
 * The upper partials separate into fast and slow losses. Keep the fractional
 * remainder of the main decay so quiet strings do not lose a whole LSB per
 * control tick. Only level[0:5] and phase[0:4] are used. */
static __attribute__((noinline)) void sz_qin(sz_voice *s, voice_t *v, int32_t *out,
    uint32_t n, const vmod_t *m, uint32_t inc, int pos, int tone, int ring,
    int slide, int press, int fan, int mix, const int8_t *soft)
{
    static const int8_t second_phase[] = {31,109,-123,12,-30};
    unsigned half=s->zone>=3, stride=half?65:129;
    if (!s->age) {
        s->phase[1]=(uint32_t)second_phase[s->zone]<<24;
        s->level[4]=0;
    }
    int loss=128-ring;
    /* D3, high RING: ~5 dB/s once the attack has settled. */
    /* K3: open at zero, hard termination at light contact, fingertip
     * at deep contact. The extra loss relaxes with the fast modes. */
    press=clamp(press,0,127);
    int flesh=press>38?press-38:0;
    int rate=25+clamp((int)v->note-42,0,84)/3+loss*loss/76+press/5+fan/20;
    rate+=(s->level[1]*flesh)>>13;
    int fast=s->level[1], slow=s->level[2];
    int high=(fast*3+slow)>>2;
    /* The long courses keep several upper modes after the pluck.
     * Crossfade the two decay rates, tapering towards E4 and under
     * firm fingertip pressure. Preserve the initial spectrum. */
    int bodyMix=clamp((65-(int)v->note)*16,0,128);
    bodyMix=(bodyMix*(128-press))>>7;
    high+=((slow-fast)*bodyMix)>>8;
    int wood=(s->level[3]*(1200+v->vel*9))>>15;
    int tail=32767-high;
    int base=(tail*(13700+pos*9))>>15;
    int second=inc<0x39000000u?((tail*(3200+tone*14))>>15):0;
    int shimmer=inc<0x26000000u?((slow*(850+tone*7))>>15):0;
    /* Below D3 the body contributes less of the third mode.
     * Ease the long decay on the wound strings. Full harmonics
     * retain their original envelope and independent mode gains. */
    int wound=clamp(50-(int)v->note,0,12);
    shimmer-=(slow*wound)>>6;
    /* Let the second and third modes build more gradually after a
     * light pluck on a wound string. Follow the contact envelope
     * so the correction fades out before the sustained portion. */
    int contact=((s->burst*wound)>>4)*(128-(int)v->vel);
    second-=contact>>9;
    shimmer-=contact>>10;
    /* Bring in the wound-string colour continuously over the octave
     * below D3. Keep the velocity and brightness contribution. */
    mix+=((256-mix)*wound*21)>>8;
    int bass=(s->zone+fan)==0;
    rate-=bass*2;
    /* Fan yin. Preserve the played pitch. A low touch excites the third
     * and fourth modes, the middle register favours the second. Blend
     * mode gains at control rate so the partials can ring separately.
     * Use the open-string phases throughout a live K4 sweep. */
    int fourth=0;
    if (fan) {
        int wet=fan+(fan==127), dry=128-wet;
        int key=v->note;
        int low=clamp((64-key)*22,0,128);
        int mid=clamp((74-key)*13,0,128);
        int bell=clamp((78-key)*15,0,128);
        int edge=clamp((fast*(180+(int)v->vel))>>8,0,32767);
        /* A firmer touch keeps more of the second mode at the attack.
         * Leave the high register sparse, even at maximum velocity. */
        int body=128-(key<63?63-key:key-63)*15;
        if (body<0) body=0;
        int f1=19500-mid*25-low*70-body*19;
        int f2=1550+mid*48-low*25+body*19+((edge*(700+mid*26))>>15);
        int f3=300+low*96+((edge*(bell*38+low*4))>>15);
        int f4=(edge*(bell*14+clamp(60-key,0,5)*3830))>>15;
        high=(high*dry)>>7;
        wood=(wood*dry)>>7;
        base=(base*dry+f1*wet)>>7;
        if (inc<0x39000000u) second=(second*dry+f2*wet)>>7;
        if (inc<0x26000000u) shimmer=(shimmer*dry+f3*wet)>>7;
        if (inc<0x1c000000u) fourth=(f4*wet)>>7;
    }
    /* The nail excites a short, brighter band on the long strings.
     * The first part of the slide overlaps the decaying contact. */
    /* A heavier pluck excites the wound string more strongly.
     * Lower the initial noise band without changing the ringing modes. */
    int nail=bass*wound;
    int grain=((s->burst>>7)*(62+v->vel+press+((nail*v->vel*3)>>5)))>>(5-3*bass);
    /* The finger speeds up and slows down with the smooth slide curve. */
    int travel_time=sz_qin_time(s,pos);
    if (slide && s->age>2304 && s->age<2304u+(unsigned)travel_time) {
        int u=((int)s->age-2304)*256/travel_time;
        /* On the long strings, nail noise already overlaps the glide.
         * Let the sliding finger speak more on the shorter courses. */
        int rub=((u*(256-u))*(slide*(press+(s->zone?128:8))))>>16;
        /* Scale friction with finger speed from D3 up. Lower wound
         * strings already have a strong contact transient.
         * Keep the original pluck and the end of travel unchanged. */
        if (!wound) rub+=(rub*s->strike)>>4;
        grain+=rub;
        /* On the wound strings the nail transient overlaps the stopped
         * note. Let the finger move quietly for short shifts, with a
         * smooth return to the original noise at each end of travel. */
        if (bass && slide<64 && press) {
            int travel=clamp(slide,0,8)*clamp(64-slide,0,8);
            int contact=clamp(press,0,32);
            int w=(u*(256-u)*travel*contact)>>17;
            w=clamp(w*3,0,256);
            grain-=(grain*((w*176)>>8))>>8;
        }
    }
    grain=(grain*(256-fan*2))>>8;
    int band=22+(pos>>3)+((bass*s->burst*(32-wound))>>13);
    int cutoff=tone>110?255:34+tone*2;
    int gain=s->level[0];
    uint32_t step2=inc*2u+(inc>>10), step3=inc*3u+(inc>>8);
    for (unsigned i=0;i<n;i++) {
        uint32_t ph=s->phase[0];
        int a=sz_read(soft,ph,half), b=sz_read(soft+stride,ph,half);
        int attack=a+(((b-a)*mix)>>8);
        int y=(attack*high+osc_sine(ph)*base)>>15;
        y+=(osc_sine(s->phase[1])*second)>>15;
        y+=(osc_sine(s->phase[2])*shimmer)>>15;
        y+=(osc_sine(s->phase[3])*wood)>>15;
        s->phase[0]+=inc;
        s->phase[1]+=step2;
        s->phase[2]+=step3;
        s->phase[3]+=26600000u;
        if (fourth) y+=(osc_sine(ph*4u)*fourth)>>15;
        if (inc>0x0b000000u)
            y+=(((osc_sine(ph)>>1)-y)*clamp((int)(inc>>20)-176,0,256))>>8;
        s->rng=1664525u*s->rng+1013904223u;
        int noise=(int)(s->rng>>16)-32768;
        s->lp+=(s->bp*band)>>8;
        s->bp+=((noise-s->lp-((s->bp*5)>>3))*band)>>8;
        y+=(clamp(s->bp,-64000,64000)*grain)>>16;
        s->smooth+=((y-s->smooth)*cutoff)>>8;
        y=(clamp(s->smooth,-32767,32767)*gain)>>15;
        out[i]+=voice_amp((y*32767)>>15,m,i)*2;
    }
    int decrement=gain*rate+s->level[4];
    s->level[4]=decrement&65535;
    s->level[0]-=decrement>>16;
    s->level[1]=sz_fall(fast,77+loss+press/3+flesh*2);
    s->level[2]=sz_fall(slow,15+loss/4);
    s->level[3]=sz_fall(s->level[3],198+loss*3);
    s->burst=sz_fall(s->burst,3150-2650*bass);
    s->bright=sz_fall(s->bright,310+loss*4);
    s->age=s->age<65536?s->age+n:s->age;
}

/* Erhu: independently evolve bow speed, finger position and bridge load.
 * Reuse modal levels for the body filters and bow memory.
 * Pos and pressure are MIDI controls. The bridge pass band stays in Hz
 * when the string moves. Two broad peaks favour different harmonics
 * on the inner and outer strings. No sample streaming or extra voices. */
static __attribute__((noinline)) void sz_erhu(sz_voice *s, voice_t *v,
    int32_t *out, uint32_t n, const vmod_t *m, const int16_t *p, int tone)
{
    int pos=p[1], ring=p[3], trem=p[4], vib=p[5], pressure=p[6], slide=s->technique;
    int vel=v->vel;
    /* Smooth changes in left-hand depth, including the gain trim. */
    if (!s->age) s->level[7]=vib*128;
    s->level[7]+=(vib*128-s->level[7])>>4;
    vib=(s->level[7]+64)>>7;
    int inner=clamp((69-(int)v->note)*24,0,256);
    if (!s->age) {
        s->level[0]=s->level[1]=s->level[2]=s->level[4]=s->level[5]=0;
        /* Select the secondary pair within the latched register. */
        s->strike=(m->pitch16 < 66*16 || (s->zone==3 && m->pitch16<86*16));
        /* Latch at note-on. Slides and vibrato must never switch tables. */
        if (s->strike && m->pitch16>=84*16) s->strike=2;
        s->level[3]=(int)(s->rng>>28)-8;
        s->slow=s->rng;
    }
    /* A slide takes time to arrive. Delay vibrato and swell through
     * the note, leaving grace notes relatively straight. */
    int duration=2944+pos*48+slide*18;
    /* The finger can start rocking as the bow grips. Ramp quickly to
     * a partial width, then ease into the full travel. Leave the
     * beginning of an upward slide clear of the left-hand pulse. */
    int wait=1470+(116-vel)*19+slide*49;
    /* Strong strokes establish the string before the first full pulse. */
    wait+=clamp(vel-100,0,22)*76;
    int elapsed=clamp((int)s->age-wait,0,16384);
    int open=clamp(elapsed*5,0,16768)+clamp((elapsed*3)>>1,0,15999);
    int slow=osc_sine(s->slow);
    int wave=osc_sine(s->lfo);
    int high=clamp((m->pitch16-76*16)>>1,0,58);
    int speed=410+vel+s->level[3]*3+(open>>10)+(slow>>10)+high;
    s->lfo+=974u*speed*n;
    s->slow+=n*(69200u+(uint32_t)vel*91u);
    s->drift+=(((int)(s->rng>>16)-32768)-s->drift)>>6;
    int rock=wave+(osc_sine(s->lfo*2u)>>3);
    int depth=(vib*open)>>15;
    depth=(depth*(222+(slow>>10)+(vel>>2)-(inner>>3)))>>8;
    if (!v->gate) depth=(depth*m->envq15)>>15;
    int motion=(rock*depth)>>12;
    int bend=motion+(s->drift>>7);
    bend-=((s->burst*(120+pressure))>>15);
    bend+=sz_slide(s->age,duration,(2628*slide)>>7);
    uint32_t inc=m->inc+(m->inc>>14)*(uint32_t)bend;

    /* Bow reversal changes grip and excites the string again, without
     * resetting oscillator phase or restarting the left-hand slide. */
    int contact=256;
    if (trem && v->gate) {
        unsigned period=8890u-trem*51u;
        /* Alternate bow direction with a small, per-stroke variation.
         * hiss is reset at note-on and is unused by the erhu filters. */
        period=(period*(1024+s->hiss))>>10;
        if (s->clock>=period) {
            s->clock=0;
            s->phase[2]^=1;
            s->hiss=(int)(s->rng>>25)-64+(s->phase[2]?53:-53);
            s->burst=23500+s->hiss*32;
        }
        unsigned left=period-s->clock;
        /* Slow near the turn, then grip the string on the return.
         * Soft contact keeps the bow change legato at low K1. */
        int travel=clamp((int)(left<s->clock?left:s->clock)>>2,0,256);
        int lift=clamp(116+trem-(pressure>>3)+(s->hiss>>4),80,227);
        contact=256-((lift*(65536-travel*travel))>>16);
    }
    if (s->clock<65536) s->clock+=n;
    int draw=osc_sine(s->phase[1]);
    s->phase[1]+=n*(43500u+vel*118u+((slow+32768)>>3));
    int swell=(draw>>4)+(slow>>5)+(s->drift>>2);
    int load=clamp(pressure+((vel-90)>>1)+(swell>>8),0,127);
    int mix=clamp(tone*2+load-77+(vel-96)/2+(pos-72)/3
        -(s->burst>>8)-(s->bright>>10)+(motion>>4)+(swell>>7)-(inner>>2),0,256);
    /* Bow speed and finger pressure move on different time scales.
     * Let the sound release between pulses even high on the outer
     * string where the body response alone stays nearly constant. */
    int shifted=osc_sine(s->lfo+0x36000000u)>>4;
    int pulse=shifted+(draw>>4)+(slow>>5);
    int weight=clamp(depth,0,66);
    int bowing=(pulse*weight)>>5;
    bowing+=((pulse-1800)*(weight*high))>>13;
    int gain=clamp(19200+ring*63+load*25+swell+(motion*3)+bowing
        -(s->bright>>3),9000,32760);
    /* Allow room for the upper string to swell without running
     * straight into the limiter at medium velocities. */
    int reserve=clamp((m->pitch16-76*16)>>1,0,32);
    reserve=(reserve*clamp(125-vel,0,46)*clamp(vib,0,48))>>10;
    gain=(gain*(256-reserve))>>8;
    gain=(gain*contact)>>8;
    /* The bow catches briefly before the pitched modes dominate.
     * Reuse the grip envelope on reversals, independent of vibrato. */
    int bite=clamp(load+vel+12,40,248);
    int grip=s->burst>>7;
    int grain=115+load*5+((grip*(grip+14)*bite)>>8);
    int band=49+(pos>>2);
    int centre=124, bridge=203+(pos>>1);
    int lp2=s->level[4], bp2=s->level[5];
    int body=42+(load>>3);
    /* The second partial carries many low sustained notes. Let it come
     * forward as bow speed rises, without adding a pitch-independent drone.
     * Both low registers use the same second-mode phase (-0.27 radians). */
    int second=(inner*clamp(1450+(swell>>1)+motion*2+(load-64)*14,0,4200))>>8;
    /* Fade into a two-partial response at the top of the outer
     * string. H2 phase follows the register of the attack. */
    int upper=clamp(((int)(inc>>20)-62)*11,0,214);
    if (s->zone>=2) second+=upper*32;
    if (inc>=0x39000000u) second=0;
    uint32_t offset=0xf5000000u;
    if (s->zone>=2) offset=s->zone==3?0xa2000000u:0x55000000u;
    /* With lighter bow contact the outer string has a clear core.
     * Crossfade to the phase-aligned fundamental, retaining the attack
     * and the existing pressed colour. Match H2 phase through slides. */
    int key=m->pitch16;
    /* The low D string carries a strong second mode. Taper the
     * response into the body resonance around G4. */
    int low=clamp((key-59*16)*7,0,256);
    low=(low*clamp((67*16-key)*10,0,256))>>8;
    if (s->zone==1) {
        int neck=s->strike?clamp(66*16-key,0,32):0;
        second+=low*(41+((load-72)>>3)-(neck>>1));
        /* Compensate the added H2 energy, including partially open
         * positions, without moving the original project fader. */
        gain=(gain*(1024-((low*270)>>8)))>>10;
    }
    /* The sustained and firmer bow spectra diverge near A4 and E5.
     * Preserve normal mid-velocity contact and expose the brighter
     * response on K3. Smooth changes of pressure over several blocks. */
    int target=pressure*128;
    if (!s->age) s->level[6]=target;
    s->level[6]+=(target-s->level[6])>>4;
    int contactPressure=(s->level[6]+64)>>7;
    int firm=clamp(contactPressure-78,0,49);
    /* The upper string brightens gradually as the bow bears down.
     * Preserve the attack and the direct pressure and tremolo controls.
     * Only change the velocity response of the sustained colour. */
    int contactZone=clamp((key-71*16)*7,0,256);
    contactZone=(contactZone*clamp((86*16-key)*8,0,256))>>8;
    int takeup=trem?0:((contactZone*(256-(s->bright>>8)))>>8);
    int colourVel=vel-((clamp(vel-96,0,31)*takeup*7)>>11);
    /* Avoid counting a forceful attack twice on a short string.
     * Saturate only the sustained spectral pressure. K3 still drives
     * bow noise, level, attack pitch and the body response directly. */
    int colourFirm=firm-((firm*takeup*224)>>16);
    /* Above the usual playing range of the pressure knob, let the
     * body resonance around 1.9 kHz emerge on the outer string.
     * Taper across the neighbouring positions. At higher velocity
     * the third partial already has a stronger attack. */
    int side=key-(75*16+8);
    int region=clamp(29-(side<0?-side:side),0,21);
    int excess=clamp(contactPressure-105,0,22);
    int push=clamp(234-vel,108,136);
    colourFirm+=(excess*region*takeup*push)>>20;
    int ease=clamp((110-colourVel)*8+(78-contactPressure)*2-firm
                   +3*(firm-colourFirm)-(swell>>7),0,122);
    ease=(ease*(256-(s->burst>>7)))>>8;
    int center=clamp((key-66*16)*5,0,256);
    int top=clamp((key-76*16)*6,0,256);
    int shoulder=clamp((key-74*16)*6,0,128);
    shoulder=(shoulder*firm)>>5;
    if (top>shoulder) shoulder=top;
    int focus=(((center*(256-shoulder))>>8)*ease)>>8;
    upper+=((256-upper)*focus)>>8;
    if (s->zone>=2 && inc<0x26000000u)
        second+=(((top*ease)>>8)*62*clamp((87*16-key)*4,0,256))>>8;
    /* Radiation shifts between H3 and H2 as the stopped length
     * shortens. Preserve the strong higher modes under a firm bow.
     * Follow the sounding position during a slide or a wide vibrato. */
    int finger=key+((bend*18)>>10);
    int highString=clamp((finger-68*16)*10,0,192);
    int crest=clamp((finger-76*16)*4,0,128);
    int softBow=clamp((110-colourVel)*8-colourFirm*5,0,96);
    int color=((highString*softBow)>>8)+crest;
    int dip=clamp(64-((finger>72*16)?finger-72*16:72*16-finger)*3,0,64);
    color=clamp(color-dip,0,176);
    /* Keep the bite of the first contact and of a bow reversal. */
    color=(color*(256-(s->bright>>8)))>>8;
    int end=clamp(finger-79*16,0,32);
    color=(color*(32-end))>>5;
    upper+=((256-upper)*color)>>8;
    int taper=clamp(158-(int)(inc>>20),0,32);
    upper-=((upper*end*taper)>>13);
    if (s->zone>=2 && inc<0x26000000u) {
        int bridgePeak=clamp(96-((finger>79*16)?finger-79*16:79*16-finger)*3,0,96);
        int throat=clamp(finger-81*16,0,32);
        second+=bridgePeak*58+throat*38;
        second-=((second*clamp((finger-84*16)*3,0,150))>>8);
    }
    /* A stopped-string shoulder near E5. Ease the second harmonic near
     * A5 on lighter draws. Both move with the finger, including slides. */
    takeup=(takeup*clamp(256-firm*8,0,256))>>8;
    if (takeup && s->zone>=2) {
        int e=finger-76*16, a=finger-81*16;
        int rise=clamp(19-(e<0?-e:e),0,19);
        int hollow=clamp(19-(a<0?-a:a),0,19);
        second+=((rise*53-((hollow*clamp(110-vel,0,12)*64)>>4))*takeup)>>8;
    }
    /* Short strings expose bow hair between the pitched modes.
     * Accent changes of grip, then follow the draw and pressure. */
    int hair=clamp((finger-78*16)*3,0,200);
    int rub=clamp(192+load+(draw>>9)+(motion>>3),96,510);
    /* A narrow reduction in sustained friction at B5. */
    int edge=finger-83*16;
    int recess=clamp(102-(edge<0?-edge:edge)*8-firm*3,0,102);
    grain+=((rub*(250+(hair-recess)*4))>>6);
    /* The string loses its pitched core briefly before the hair
     * grips again. Keep some friction through this transition. */
    grain+=((256-contact)*(256-contact))>>1;
    /* Vary the string spectrum with the draw. Keep the fundamental
     * crossfade within its original range at the top of the neck. */
    if (trem) {
        int direction=s->hiss;
        upper+=((upper<128?upper:256-upper)*direction)>>8;
        second-=(second*direction)>>9;
    }
    /* At the top of the outer string the bridge changes colour over
     * the draw. Offset its response from peak pitch with the existing
     * shifted pulse. Keep some independent drift on straight notes. */
    int pull=0;
    if (!trem && key>78*16 && key<87*16) {
        /* Let the fundamental speak first around Bb5. As the bow
         * settles, return to the sustained response. Hard attacks
         * already have a stronger fundamental. */
        int delta=key-82*16;
        int ridge=clamp(32-(delta<0?-2*delta:delta),0,32);
        int onset=clamp((7900-(int)s->age)>>4,0,256);
        int touch=clamp(114-vel,0,18);
        second-=(ridge*onset*touch)>>5;
        int arch=clamp((key-78*16)*7,0,256);
        arch=(arch*clamp((87*16-key)*6,0,256))>>8;
        arch=(arch*(256-(s->bright>>8)))>>8;
        int rockTone=clamp((s->drift>>1)-motion-((shifted*weight*35)>>10),-5100,5100);
        int swing=(rockTone*arch)>>8;
        second+=(swing*11)>>3;
        int brush=clamp(105+(rockTone>>4)+(s->drift>>4),-120,340);
        /* Let bow hair through on light draws. At full pressure the
         * upper string already has enough friction. */
        if (s->zone==3 && s->strike)
            brush+=(140*clamp(127-load,0,50))>>5;
        grain+=(grain*((brush*arch)>>8))>>8;
        /* The bow seats quietly below C6. Bring the hair back
         * across the draw, sooner and stronger on the shortest string.
         * Fade continuously through the adjacent semitones. */
        int seat=clamp(((int)s->age-3650)>>4,0,256);
        int mid=clamp(key-82*16,0,16);
        int neck=clamp(key-83*16,0,16);
        int span=clamp(key-81*16,0,16)*clamp(87*16-key,0,16);
        int catchGain=-36-((mid*3)>>1)+neck*9;
        int bowGain=(((mid-neck)*clamp(157-load,32,94))>>4)+neck*12;
        int extra=catchGain+(((bowGain-catchGain)*seat)>>8);
        grain+=(grain*((extra*span)>>8))>>8;
        /* Focus contact noise closer to the low partials, compensating
         * for the energy lost as the filter bandwidth narrows. */
        band+=((36+((pos-72)>>3)-(hair>>4)-band)*span)>>8;
        grain+=(grain*((span*5)>>3))>>8;
        /* Near B5 the bow noise crests just after a pressed attack.
         * Ease that crest without suppressing the catch or the tail. */
        int peak=clamp(vel-98,0,16)*clamp(contactPressure-78,0,16);
        peak=(peak*(mid-neck))>>4;
        int fade=clamp(((int)s->age-7400)>>5,0,256);
        int pulseGain=(fade*clamp((34400-(int)s->age)>>5,0,256))>>8;
        int hold=(peak*pulseGain)>>8;
        grain-=(grain*((hold*72)>>8))>>8;
        second+=hold*4;
        upper=clamp(upper+(swing>>8),0,256);
        /* Restore some of the draw lost when the two partials trade
         * strength. Leave the attack alone and ease off on light bows. */
        int drive=clamp(vel-78,8,36);
        int force=clamp(s->drift+(draw>>4)+((shifted*weight*drive)>>11),-5800,4800);
        int amount=(arch*clamp(((int)s->age-1800)>>4,0,256))>>8;
        amount=(amount*clamp((key-79*16)*16,0,256))>>8;
        /* The upper string can hit the gain ceiling while the bow
         * accelerates. Make room for the first pressure pulses, then
         * hand the level back to the natural draw as the bow slows. */
        int room=clamp((25400-(int)s->age)>>5,0,256);
        int relief=(amount*clamp(vel-98,0,22)*room)>>8;
        pull=((amount*force)>>8)-(relief+((relief*clamp(weight-40,0,24))>>6));
    }
    /* Erhu only uses phases 0..2. Smooth the signed gain offset across
     * audio blocks, including the transition back to tremolo. */
    int follow=(int32_t)s->phase[7];
    follow+=(pull-follow)>>3;
    if (!pull && follow>=-7 && follow<0) follow=0;
    s->phase[7]=(uint32_t)follow;
    if (follow) gain=clamp(gain+follow,4500,32760);
    grain=clamp(grain,0,32760);
    band+=8+(hair>>4)+(draw>>12)+(grip>>3);
    int cutoff=clamp(55+tone+load/3-((inner*92)>>8),42,234);
    if (!v->gate) {
        grain=(grain*m->envq15)>>15;
        cutoff=(cutoff*(160+(m->envq15>>8)))>>8;
        mix=(mix*(110+(m->envq15>>8)))>>8;
    }
    unsigned half=s->zone>=3;
    unsigned off=half ? 774+(s->zone-3)*130 : s->zone*258;
    const int8_t *soft=sz_wave[sz_index[1]]+off,*hard=soft+(half?65:129);
    /* Latch at note-on so a bend cannot switch tables mid-stroke. */
    if (s->zone==3 && s->strike) {
        /* Two pairs of 64-point cycles, soft then hard in each pair. */
        soft=sz_erhu_high+130u*(s->strike-1u); hard=soft+65;
    }
    if (s->zone==1 && s->strike) {
        soft=sz_erhu_d; hard=soft+129;
        /* Taper the D-string shoulder before the next position. */
        mix=(mix*clamp((66*16-key)*4,48,256))>>8;
        /* Restore the soft attack after the second-mode
         * trim. Fade the compensation out over the first 32 velocities. */
        if (vel<32) gain+=((32760-gain)*(32-vel))>>7;
    }
    if (!s->zone) gain=(gain*228)>>8;
    int lp=s->level[0], bp=s->level[1], friction=s->level[2];
    for (unsigned i=0;i<n;i++) {
        uint32_t ph=s->phase[0];
        s->phase[0]+=inc;
        int a=sz_read(soft,ph,half), b=sz_read(hard,ph,half);
        int y=a+(((b-a)*mix)>>8);
        if (upper) y+=(((osc_sine(ph)>>1)-y)*upper)>>8;
        y+=(osc_sine(ph*2u+offset)*second)>>15;
        /* Grain is strongest as the bow catches and is weakly modulated
         * by the oscillating string throughout the stroke. */
        s->rng=1664525u*s->rng+1013904223u;
        int noise=(int)(s->rng>>16)-32768;
        s->lp+=(s->bp*band)>>8;
        s->bp+=((noise-s->lp-((s->bp*5)>>3))*band)>>8;
        friction+=((clamp(s->bp,-60000,60000)-friction)>>2);
        int rasp=((s->bp-friction)*(16384+(y>>2)))>>15;
        y+=(clamp(rasp,-60000,60000)*grain)>>15;
        /* Parallel soundbox and bridge responses, Q10 frequency, damping 0.5. */
        lp+=(bp*centre)>>10;
        bp+=((y-lp-(bp>>1))*centre)>>10;
        lp2+=(bp2*bridge)>>10;
        bp2+=((y-lp2-(bp2>>1))*bridge)>>10;
        y=((y*204+bp*body+bp2*38)>>8);
        s->smooth+=((y-s->smooth)*cutoff)>>8;
        out[i]+=voice_amp((clamp(s->smooth,-32767,32767)*gain)>>15,m,i)*2;
    }
    s->level[0]=lp; s->level[1]=bp; s->level[2]=friction;
    s->level[4]=lp2; s->level[5]=bp2;
    s->age=s->age<65536?s->age+n:s->age;
    s->burst=sz_fall(s->burst,1180+vel*5);
    s->bright=sz_fall(s->bright,224+vel);
}

/* Control rate only. Keep the same bridge during left-hand bends. */
static __attribute__((noinline)) const int8_t *sz_zheng_source(int key,const int8_t *base)
{
    static const uint8_t bridge[]={1,1,1,1,2,2,2,3,3,0,0,4,0,4,4,4,5,5,5,5,5};
    if (key<55 || key>75) return base;
    int line=bridge[key-55];
    return line?sz_zheng[line-1]:base;
}

static __attribute__((noinline)) int sz_pluck_loss(const voice_t *v,const sz_voice *s,const int16_t *p)
{
    int pi=s->id==5, loss=128-p[3];
    int key=v->note, bright=s->bright;
    int fall=(pi?67+loss*loss/60:22+loss*loss/105)+key/5;
    /* Two stages: rapid soundboard loss, then a slower string tail.
     * Keep wound bass strings ringing and let RING scale both stages. */
    if (!pi) {
        int lift=clamp((key-48)*14,0,128);
        int slope=clamp((key-58)*3,0,35);
        int rate=9+slope+((bright*(378+slope*4))>>15);
        /* B4 and E5 lose less energy to the bridge just after the
         * attack. Interpolate over the neighbouring semitones and
         * follow the original string during pressure bends. */
        if (key>=70 && key<=77 && !p[4] && !p[6] && !p[7] &&
            s->age==s->clock && s->age>=1024 && s->age<32768 && v->gate) {
            int b=__builtin_abs(key-71);
            int e=__builtin_abs(key-76);
            int sustain=2-(b<e?b:e);
            /* Leave the nail contact alone. Hard strokes already
             * carry further into the sustained part of the note. */
            int carry=144-clamp((int)v->vel-98,0,24)*2;
            rate-=(bright*(sustain*carry))>>15;
        }
        fall+=(((rate*lift)>>7)*clamp(loss+92,92,160))>>7;
        /* A stopped tremolo leaves the string free. The voice release
         * already damps it. Ease the extra loss only after a repeat,
         * retaining the player's short RING settings and last accent. */
        if (!v->gate && p[4] && s->clock<s->age)
            fall-=(fall*clamp(92-loss,0,56))>>6;
    }
    return fall;
}

/* Fit the initial sweep before the first repeated stroke. Use the
 * nominal speed so alternating stroke lengths cannot move the attacks. */
static inline unsigned sz_zheng_gap(int tool,int roll)
{
    unsigned gap=3680-25*tool;
    unsigned limit=(8010-46*roll)>>3;
    return roll && gap>limit?limit:gap;
}

static __attribute__((noinline)) int sz_thumb_pressure(sz_voice *s,int roll,int energy)
{
    /* Keep the thumb pressure across strokes. Use a separate
     * byte from the timing jitter and leave the ringing string
     * free to decay under a softer stroke. */
    int pressure=(int)((s->rng>>8)&255);
    s->strike=(s->strike+pressure+1)>>1;
    /* Let successive strokes vary in strength while the previous
     * string motion rings on. Narrow the range for faster rolls. */
    int depth=244-clamp(roll-103,0,24)*2;
    return clamp(energy+((int)s->strike-128)*depth,12000,32767);
}

/* Share pressure across each five-finger cycle. The accent uses
 * separate random bits from the timing of the next stroke. */
static __attribute__((noinline)) int sz_wheel_pressure(sz_voice *s,int weight,int point)
{
    /* A middle-course stroke begins at the new finger's displacement. */
    if (s->zone==1) s->phase[0]=(uint32_t)(128+point)<<22;
    /* Steady pressure between rotations on the middle course. Retain each
     * finger's accent and the independent jitter on each stroke. */
    if (s->slow==0 || !s->strike) {
        int width=s->zone==1?80:104;
        int pressure=100-width/2+(((s->rng>>12)&127)*width>>7);
        /* The first four fingers follow the opening pick. Keep a
         * light rotation from dropping away before the thumb returns. */
        if (!s->strike && s->zone==1) pressure=100+((pressure-100)>>2);
        s->strike=pressure;
    }
    return clamp(weight*(int)s->strike*2+(int)(s->rng&4095)-2048,9000,32767);
}

/* Resolve the gesture once per control tick, before the string bank. */
typedef struct { int pos, elapsed, main_age; unsigned gap; } sz_stroke;
static __attribute__((noinline)) sz_stroke sz_pick_stroke(sz_voice *s,const voice_t *v,const int16_t *p)
{
    int pi=s->id==5, pos=p[1], roll=p[4], tool=p[6];
    static const uint8_t length[]={145,108,100,109,178,124,132};
    static const uint8_t weight[]={125,101,110,72,119,124,108};
    /* Each digit strikes at its own contact point. The last two
     * impacts ring independently in phases 6 and 7 on the pipa.
     * On the guzheng those slots belong to the pentatonic rake. */
    static const int8_t point[]={-9,13,28,41,-22,0,16};
    if (!s->age) {
        s->level[4]=s->level[5]=s->level[6]=s->level[7]=0;
        s->slow=pi?0:5;
        s->strike=pi?0:128;
        /* Restrain only a wheel that starts with the note. No sudden
         * gain change when wheel is engaged over a ringing string. */
        if (pi && s->zone==1 && roll && !s->technique)
            s->level[0]=s->level[2]=28672;
        s->level[3]=0;
    }
    /* Five-finger wheel. Recover after the thumb, keep slow
     * passages steadier and scale the jitter with the current
     * speed so a live rate change cannot invert the interval. */
    int period, spacing=0;
    if (pi) {
        /* Continuous at 64 and 94, with less travel per step at speed. */
        spacing=roll<64?8890-70*roll:roll<94?7354-46*roll:6038-32*roll;
        int spread=clamp(roll-27,24,64);
        int offset=length[s->slow]-128+(s->level[7]>>2);
        period=(spacing*(128+((offset*spread)>>6)))>>7;
    } else period=(((8010-46*roll)*length[s->slow])>>7);
    int next=period+(pi?0:s->level[7]);
    if (roll && v->gate) {
        /* Lightly stop the zheng string on both thumb passes. */
        if ((unsigned)(next-1-s->clock)<440u) {
            int damping=pi?(s->zone==1?8200:1900):4000;
            s->level[0]=sz_fall(s->level[0],damping);
            s->level[2]=sz_fall(s->level[2],damping);
        }
        else if ((int)s->clock>=next) {
            s->clock=0;
            s->level[7]=(int)(s->rng>>24)-128;
            /* Thumb turns vary within a stroke pair. Scale the timing
             * with the chosen rate, keeping the pipa wheel independent. */
            if (!pi) s->level[7]=(s->level[7]*(int)period)>>9;
            if (++s->slow==(pi?5:7)) s->slow=pi?0:5;
            int w=weight[s->slow];
            int energy=pi?sz_wheel_pressure(s,w,point[s->slow]):
                sz_thumb_pressure(s,roll,w*224+(s->rng>>20));
            s->burst=s->bright=s->level[1]=s->level[2]=energy;
            if (pi) {
                int slot=(s->level[6]^=1);
                s->level[4+slot]=s->burst>>2;
                s->phase[6+slot]=0;
            }
        }
    }
    if (roll) pos=clamp(pos+point[s->slow],0,127);
    /* Rake through five pentatonic strings, or brush the other three
     * pipa strings. Each sounds on through subsequent attacks. */
    unsigned gap=pi?192+pos*5:sz_zheng_gap(tool,roll);
    /* Keep all three brush strings ahead of the shortest wheel interval. */
    if (pi && roll && gap>(unsigned)spacing/6) gap=(unsigned)spacing/6;
    int rake=!pi && tool;
    int elapsed=(int)(pi && roll && v->gate?s->clock:s->age);
    int main_age=elapsed-(rake?5*(int)gap:0);
    if (rake && main_age>=0 && main_age<CTL)
        s->burst=s->bright=s->level[1]=s->level[2]=32767;
    return (sz_stroke){pos,elapsed,main_age,gap};
}

/* Prepare the auxiliary strings once per block, only during a
 * zheng rake or pipa brush. */
static __attribute__((noinline)) void sz_pick_strings(sz_voice *s,uint32_t inc,int depth,
        sz_stroke pick,unsigned count,uint32_t *step,int *amp,const int8_t **parts,
        const int8_t *soft,const int8_t *touch)
{
    int pi=s->id==5, elapsed=pick.elapsed;
    unsigned gap=pick.gap;
    static const uint16_t ratio[]={2048,2299,2580,3069,3444,5468,6137,8192};
    for (unsigned j=0;j<count;j++) {
        int t=elapsed-(int)((j+pi)*gap);
        if (t>=0 && t<CTL && j+pi) s->burst=pi?depth*160:18900;
        step[j]=(inc>>12)*ratio[j+5*pi];
        /* Above the wave band, use the sparse harmonic table. Choose
         * the spectrum once per control tick for each extra string. */
        parts[j]=step[j]<0x0b000000u?soft:touch;
        amp[j]=t<=0 || step[j]>=0x38000000u?0:
            pi?(clamp(t>>1,0,112)*depth)>>7:clamp(165-(t>>6),0,165);
    }
}

/* Guzheng and pipa. level[0..3] hold string energy, upper modes,
 * stroke strength and a Q16 remainder for quiet tails. slow indexes
 * the next stroke pattern. The mid-course wheel resets only the main string. */
static __attribute__((noinline)) void sz_pluck(sz_voice *s,voice_t *v,int32_t *out,
        uint32_t n,const vmod_t *m,const int16_t *p,int tone)
{
    int pi=s->id==5, roll=p[4], tool=p[6], depth=s->technique;
    int fan=pi?0:depth;
    unsigned half=s->zone>=3;
    unsigned off=half?774+(s->zone-3)*130:s->zone*258;
    const int8_t *soft=sz_wave[sz_index[s->id]]+off,*hard=soft+(half?65:129);
    int key=v->note;
    if (!pi && !half) {
        soft=sz_zheng_source(key,soft);
        hard=soft+129;
    }
    const int8_t *touch=sz_touch+(off>>1);
    sz_stroke pick=sz_pick_stroke(s,v,p);
    int pos=pick.pos;
    int rake=!pi && tool;
    int main_mix=pi?256-depth:clamp(pick.main_age,0,256);
    int lfo=osc_sine(s->lfo);
    s->lfo+=n*(pi?614000u:493000u);
    int hand=clamp(((int)s->age-2300)*5,0,32767);
    int bend=(((lfo+(pi?0:16384))*p[5]>>14)*hand)>>15;
    bend+=(s->burst*(pi?156:100))>>15;
    uint32_t inc=m->inc+(m->inc>>14)*(uint32_t)bend;
    uint32_t other=inc+(inc>>14)*(pi?12+5*tool:18);
    unsigned count=rake?5:pi && depth?3:0;
    uint32_t step[5];
    int amp[5];
    const int8_t *parts[5];
    if (count) sz_pick_strings(s,inc,depth,pick,count,step,amp,parts,soft,touch);
    int color=clamp(tone+v->vel/3-34+(pos-64)/3,0,127);
    int mix=(color*(s->bright+4800))>>14;
    if (mix>256) mix=256;
    int wound=clamp((62-key)*32,0,128);
    int floor=97+wound;
    int high=pi?156+((s->level[1]*3)>>10):floor+(((246-floor)*s->level[1])>>15);
    high-=clamp((int)(inc>>20)-176,0,high);
    /* Finger contact excites a short, position-dependent band of
     * soundboard noise. The pitched modes live much longer. */
    int nail=(s->burst*((pi?57:36)+(color>>2)+(pi?tool>>3:0)))>>8;
    /* Vary the brief fingernail click on mid-course wheel
     * reattacks. Leave the opening pluck and string modes alone. */
    if (pi && s->strike && s->zone==1) {
        /* Use the wheel's signed spacing offset for the contact as well.
         * Give the nail a little more edge before a longer interval. */
        nail+=(s->burst*(192+s->level[7]))>>7;
    }
    int band=(pi?92:54)+(pos>>2);
    /* Only the returning zheng thumb catches the edge of the nail.
     * Leave the ringing string and the opening pluck untouched. */
    if (s->slow==6 && roll) {
        nail+=s->burst>>3;
        band+=36;
    }
    int edge_mix=0;
    /* Low zheng strings. As a sustained tremolo settles, alternate the
     * bright edge of the returning nail and the softer outward contact.
     * Keep the opening, glissandi and harmonics unchanged. */
    if (!pi && roll && !rake && !fan && key<60 && s->slow>=5) {
        /* On release keep the last contact depth. A short note must
         * not start changing colour after the thumb leaves the string.
         * Only the pipa uses this slot for a decaying brush string. */
        if (v->gate) s->level[5]=clamp((int)(s->age>>6)-320,0,96);
        int fade=s->level[5];
        edge_mix=fade;
        int back=s->slow==6;
        int touch_gain=(fade*(back?208:112))>>7;
        nail+=(s->burst*touch_gain)>>7;
        band+=(fade*104)>>7;
        if (back) {
            int lift=((s->bright-s->burst)*fade)>>15;
            mix-=(mix*lift)>>7;
        }
    }
    /* Keep the zheng contact short and lighter than the pipa pick. */
    int snap=s->burst>>(pi?1:4);
    int mode=(s->bright*(pi?-4100:2600))>>15;
    /* Drive the lower zheng and pipa soundboards from the string.
     * Fade out the extra zheng resonance by F4. Above it, keep the
     * previous short attack mode. */
    int board=pi?124:85;
    int wet=pi?84:clamp((65-(int)v->note)*16,0,48);
    int dry=pi?208:256-wet;
    int wood=pi?0:(s->bright*((48-wet)*3400/48))>>15;
    uint32_t phase=(uint32_t)s->level[6];
    int box=s->lp, vel=s->drift;
    int level=s->level[0];
    int target=s->level[2];
    int cutoff=clamp(58+tone*2,40,255);
    int amount=(pi?tool:40)*high>>8;
    /* Keep the leading edge present as the middle courses decay faster.
     * A repeated stroke or a rake already carries energy across attacks. */
    int boost=clamp(28+(key-53)*8,24,130);
    /* Restore power lost to the short finger stops. The opening
     * attack and single plucks retain their gain. A brush already
     * adds three strings, so taper the correction with its depth. */
    int trim=pi?(s->strike?356-(depth*3>>2):256):256+(roll || rake?boost/2:boost);

    for (unsigned i=0;i<n;i++) {
        uint32_t ph=s->phase[0];
        int a=sz_read(soft,ph,half), b=sz_read(hard,ph,half);
        int y=a+(((b-a)*mix)>>8);
        int pure=osc_sine(ph)>>1;
        y=pure+(((y-pure)*high)>>8);
        y+=((sz_read(soft,s->phase[1],half)-a)*amount)>>8;
        if (inc<0x28000000u) y+=(osc_sine(s->phase[2])*mode)>>15;
        s->phase[0]+=inc;
        s->phase[1]+=other;
        s->phase[2]+=3u*inc+(inc>>8);
        if (fan) y+=((sz_read(touch,ph,half)-y)*(fan+(fan==127)))>>7;
        if (count) {
            int chord=y*main_mix;
            for (unsigned j=0;j<count;j++) if (amp[j]) {
                uint32_t u=s->phase[3+j];
                int part=sz_read(parts[j],u,half);
                chord+=part*amp[j];
                s->phase[3+j]+=step[j];
            }
            y=chord>>8;
        }
        s->rng=1664525u*s->rng+1013904223u;
        int noise=(int)(s->rng>>16)-32768;
        s->hiss+=(s->bp*band)>>8;
        s->bp+=((noise-s->hiss-((s->bp*5)>>3))*band)>>8;
        int tip=s->bp+(((s->hiss-s->bp)*edge_mix)>>7);
        y+=((tip>>2)*nail)>>14;
        y+=((y>>2)*snap)>>13;
        if (pi && inc<0x28000000u) {
            y+=(osc_sine(s->phase[6])*s->level[4]+osc_sine(s->phase[7])*s->level[5])>>15;
            s->phase[6]+=inc*2u+(inc>>9);
            s->phase[7]+=inc*3u+(inc>>8);
        }
        box+=(vel*board)>>10;
        vel+=((y-box-(vel>>1))*board)>>10;
        y=((y*dry+vel*wet)>>8);
        if (wood) {
            y+=(osc_sine(phase)*wood)>>15;
            phase+=34380000u;
        }
        s->smooth+=((y-s->smooth)*cutoff)>>8;
        if (level<target) level+=(target-level+63)>>6;
        out[i]+=voice_amp((clamp(s->smooth,-32767,32767)*((level*trim)>>8))>>15,m,i)*2;
    }
    int fall=sz_pluck_loss(v,s,p);
    int dec=level*fall+s->level[3];
    s->level[3]=dec&65535;
    if (!pi) s->level[6]=(int32_t)phase;
    s->lp=box; s->drift=vel;
    s->level[4]=sz_fall(s->level[4],430);
    if (pi) s->level[5]=sz_fall(s->level[5],490);
    s->level[0]=level-(dec>>16);
    s->level[2]=sz_fall(target,fall);
    s->level[1]=sz_fall(s->level[1],pi?180:65);
    s->bright=sz_fall(s->bright,(pi?540:395)+(128-p[3])*2);
    s->burst=sz_fall(s->burst,pi?3170:5000);
    if (s->age<65536) s->age+=n;
    if (s->clock<65536) s->clock+=n;
}

/* Linear crossfade over two semitones on either side of the mode.
 * The pitch offset is bounded by the 36-semitone register table. */
static inline int sz_reed_zone(int offset)
{
    int distance=offset<0?-offset:offset;
    return clamp(128-(distance>>1),0,128);
}

/* Dizi, sheng, bawu. Group additive model. Independent envelopes for
 * the fundamental, even / odd low modes and upper reed or dimo band.
 * Use the common sine table for H1-H4, one short cycle for H5-H11. */
static __attribute__((noinline)) void sz_wind(sz_voice *s,voice_t *v,int32_t *out,
        uint32_t n,const vmod_t *m,const int16_t *p,int tone)
{
    int di=s->id==2, sh=s->id==22, reed=!di && !sh;
    int pos=p[1], ring=p[3], tongue=p[4], vibrato=p[5], tool=p[6], depth=s->technique;
    int vel=v->vel;
    int contact=256;
    if (tongue && v->gate) {
        unsigned period=8890u-51u*tongue;
        if (s->clock>=period) {
            s->clock=0;
            s->burst=28500;
            s->bright=21000;
        }
        unsigned left=period-s->clock;
        contact=43+clamp((int)(left<s->clock?left:s->clock)/4,0,213);
    }
    /* The slower breath swell and faster pitch vibrato are offset.
     * Both start after the tongue transient. */
    int vibr=osc_sine(s->lfo), swell=osc_sine(s->slow);
    s->lfo+=n*((di?492000u:sh?448000u:550000u)+(uint32_t)vel*362u);
    s->slow+=n*(82900u+pos*161u);
    s->drift+=(((int)(s->rng>>16)-32768)-s->drift)>>5;
    int onset=clamp(((int)s->age-2850)*4,0,32767);
    int depthV=(onset*vibrato)>>15;
    int flutter=0, ripple=0, shade=0;
    if (di) {
        /* Breath and rolling tongue are independent. A broad fluctuation
         * of the air jet changes the speed and reach of both gestures. */
        int flow=osc_sine(s->phase[2]);
        s->phase[2]+=n*(51700u+vel*59u);
        /* Keep the slower pulse of a sustained phrase through K2=77.
         * A deeper gesture also increases its rate, independently of K1. */
        int lift=vibrato>77?(vibrato-77)*2300:0;
        s->lfo+=n*(uint32_t)(18000+lift+flow+(swell>>1));
        depthV=(depthV*(256+(swell>>9)+(flow>>10)))>>8;
        /* Centre bangdi flutter at K3=80. Taper the rate change
         * across the bore blend so the qudi keeps its own speed. */
        int rate=(6096-depth*48)*tool;
        /* Let the tongue follow small irregularities of the air jet.
         * The step stays positive even at the lowest possible drift. */
        s->phase[1]+=n*(uint32_t)(2575820+vel*1920+depth*1000+swell*3+flow*2+s->drift*64+rate);
        int roll=osc_sine(s->phase[1]);
        flutter=((32767-roll)*tool)>>16;
        /* A stronger roll still pulses the level and pitch. Let the
         * bright air column carry through the troughs at high K3.
         * Scale the depth before modulation to avoid flattening peaks. */
        int reach=80-__builtin_abs(80-tool);
        /* Floor division by three for 0..80, shared by both paths. */
        shade=((((32767-roll)*reach)>>16)*171)>>9;
        ripple=(roll*tool)>>14;
    }
    /* Sheng pressure pulses affect level much more than reed pitch.
     * Slow abdominal pulsation, moving into faster throat accents. */
    if (sh) {
        s->lfo+=n*(uint32_t)(clamp(vibrato-84,0,43)*3920-74000+(swell>>2));
        vibr>>=3;
    }
    int bend=((vibr*depthV)>>14)+(s->drift>>7)+ripple;
    bend-=(s->burst*(di?121:sh?54:156))>>15;
    int open=0;
    if (reed) {
        bend+=sz_slide(s->age,7000,tool*14);
        /* Track the open hole in the bore table below. Do not attenuate H3 twice. */
        open=(clamp((2400-vibr)>>4,0,256)*clamp(((int)s->age-3660)>>2,0,256)*depth)>>15;
        bend+=open*8;
    }
    uint32_t inc=m->inc+(m->inc>>14)*(uint32_t)bend;

    /* On dizi the pressure crest follows the pitch crest by about
     * 1/18 cycle. Keep the reed instruments' phase lead. */
    uint32_t breathPhase=0x36000000u;
    /* A strong pulse can bend farther without pumping the level. */
    int response=40;
    if (di) {
        breathPhase=0xf2000000u;
        response=65;
        if (depthV>80) depthV=80;
    }
    int breath=osc_sine(s->lfo+breathPhase);
    int motion=((breath*depthV)>>15)+(swell>>10)+(s->drift>>8);
    int pressure=clamp(tone+(vel-100)/2+(pos-55)/4+(motion>>1)-shade,0,127);
    int gain=clamp(20600+ring*65+motion*response-flutter*90-open*10,1024,32767);
    gain=(gain*contact)>>8;
    if (sh) {
        int trough=((32767-breath)*depthV)>>16;
        gain=(gain*(256-trough-(clamp(depthV-84,0,43)*trough>>7)))>>8;
        /* Give soft attacks more time for the reed to catch. */
        gain=(gain*clamp(18+(((int)s->age*(130+vel+(vel>>1)))>>10),18,256))>>8;
    }
    int family=di?0:sh?2:3;
    int key=clamp((m->pitch16>>4)-60,0,36);
    /* Follow the sounding bore through slides and finger changes.
     * Approximate the local ratio change as 1024 units per semitone. */
    int frac=0, resonance=0, zone=0;
    if (reed) {
        int pitch=clamp((m->pitch16-960)*8+((bend+4)>>3),0,36*128);
        key=pitch>>7;
        frac=pitch&127;
        resonance=sz_reed_zone(pitch-7*128);
        zone=clamp((12*128-pitch)>>1,0,128);
    }
    const uint8_t *base=sz_air_amp[family][key];
    const uint8_t *altAmp=sz_air_amp[1][key];
    int mix=di?depth+(depth==127):0;
    if (reed) {
        altAmp=sz_air_amp[3][key+(key<36)];
        mix=frac;
    }
    int amp[5];
    for (int j=0;j<5;j++) {
        int value=base[j]+(((altAmp[j]-base[j])*mix)>>7);
        /* Ease spectral changes on bends and live flute morphs. */
        if (!s->age) s->level[j]=value*256;
        s->level[j]+=(value*256-s->level[j])>>3;
        amp[j]=(s->level[j]+128)>>8;
    }
    int soft=s->bright>>8, onsetLoss=s->burst>>8;
    int fade=v->gate?256:136+(m->envq15>>8);
    /* Ease the shift from ringing dimo to the softer flutter tail.
     * While the key is held, both paths retain unity gain. */
    if (di && tool<32) fade=256+(((fade-256)*tool)>>5);
    /* Pressure and soft are 0..127. Only the top of the even
     * range and the bottom of the odd range can cross their limits. */
    int even=194+pressure-(sh?soft:soft/2);
    if (even>320) even=320;
    /* The pipe and free reed speak at slightly different rates.
     * Hold back the sheng fourth partial and the bawu nasal band. */
    int pipe=sh?256-soft+(swell>>10):256;
    int odd=184+pressure-(reed?soft+onsetLoss/2:soft/2);
    if (odd<46) odd=46;
    /* pressure <= 127, so edge cannot exceed 352. */
    int edge=98+pressure*2-soft-onsetLoss/2-shade;
    if (edge<20) edge=20;
    if (reed) {
        /* Stronger pressure brings out H3 below the high register. */
        int drive=vel-109+(motion>>3);
        int focus=sz_reed_zone(key*128+frac-11*128);
        int load=clamp(drive+((drive*focus)>>5),-52,68);
        int delta=(clamp(load,-28,24)*zone)>>7;
        delta+=((load*focus)>>8);
        odd=clamp(odd+delta,38,395);
        amp[0]=(amp[0]*(256-delta))>>8;
        /* Let the upper resonance lock in only under pressure. */
        int unloaded=clamp(110-vel,0,40)*resonance;
        edge=clamp(edge-(unloaded>>5),20,370);
        amp[0]+=(amp[0]*(unloaded>>6))>>8;
        resonance-=unloaded>>6;
    }
    /* Suppress upper groups before they reach Nyquist. */
    int freq=(int)(inc>>20);
    amp[1]=(amp[1]*even*fade)>>16;
    amp[2]=(amp[2]*odd*fade)>>16;
    amp[3]=(((amp[3]*even*fade)>>16)*pipe)>>8;
    amp[4]=(amp[4]*edge*fade)>>16;
    amp[4]=(amp[4]*clamp((181-freq)*6,0,256))>>8;
    amp[3]=(amp[3]*clamp((490-freq)*4,0,256))>>8;
    amp[2]=(amp[2]*clamp((640-freq)*3,0,256))>>8;
    amp[1]=(amp[1]*clamp((972-freq)*2,0,256))>>8;
    int drone=(sh && freq<610)?(depth*(256-soft))>>8:0;
    int band=(di?93:sh?61:53)+(pos>>2);
    /* Keep ordinary dizi attacks clear. Add turbulent air as
     * the player raises the flutter tongue control. */
    int air=sh?tool:di?53+(tool>>2):39;
    int hiss=air*(di?13:6)+((air*(s->burst+s->bright))>>10);
    hiss+=((air*motion)>>5);
    /* Bring out the lower breath band as the tongue releases.
     * Taper more gradually from E5 to E6 as the bore shortens. */
    if (di) {
        int body=clamp(32-key,0,16);
        band-=body;
        hiss+=((256-soft-onsetLoss)*body*28)>>8;
    }
    int buzz=di?pressure+101-(mix>>1)+flutter/4:0;
    if (buzz>236) buzz=236;
    int cutoff=111+tone+(pos>>2);
    if (cutoff>255) cutoff=255;
    const int8_t *top=sz_air_upper[family];
    const int8_t *alt=sz_air_upper[reed?4:1];
    int upperMix=reed?resonance:mix;
    for (unsigned i=0;i<n;i++) {
        uint32_t ph=s->phase[0];
        s->phase[0]+=inc;
        int upper=sz_read(top,ph,1);
        if (upperMix) upper+=((sz_read(alt,ph,1)-upper)*upperMix)>>7;
        int y=osc_sine(ph)*amp[0]+osc_sine(ph*2u+0x38000000u)*amp[1]
             +osc_sine(ph*3u+0x16000000u)*amp[2]+osc_sine(ph*4u+0xb8000000u)*amp[3]
             +upper*amp[4];
        y>>=8;
        if (drone) {
            uint32_t h=s->phase[4];
            s->phase[4]+=inc+(inc>>1);
            y=((y*(512-drone))>>9)+(((osc_sine(h)+(osc_sine(h*2u)>>1))*drone)>>10);
        }
        s->rng=1664525u*s->rng+1013904223u;
        int noise=(int)(s->rng>>16)-32768;
        s->lp+=(s->bp*band)>>8;
        s->bp+=((noise-s->lp-((s->bp*5)>>3))*band)>>8;
        int breathNoise=clamp(s->bp,-61000,61000);
        /* The membrane is driven by the periodic air column. */
        y+=(breathNoise*(hiss+((y*buzz)>>12)))>>15;
        s->smooth+=((y-s->smooth)*cutoff)>>8;
        out[i]+=voice_amp((clamp(s->smooth,-32767,32767)*gain)>>15,m,i)*2;
    }
    s->burst=sz_fall(s->burst,di?2190:sh?1460:1690);
    s->bright=sz_fall(s->bright,di?720:sh?2100+vel*18:1100+vel*15);
    if (s->age<65536) s->age+=n;
    if (s->clock<65536) s->clock+=n;
}

/* Calculate the eight modes once per block, outside the sample loop. */
static __attribute__((noinline)) void sz_strike(sz_voice *s,uint32_t *step,int *amp,
        uint32_t inc,uint32_t unbent,int kit,int ring,int rim,int pos,int color,int damp)
{
    unsigned id=s->id;
    static const uint8_t rows[NELEM(sz_bodies)]={[13]=1,[27]=2,[28]=3,[29]=4,[30]=5,[31]=6,
        [SZ_TANGGU]=7,[SZ_XIAOLUO]=8,[SZ_PENGLING]=9,[SZ_BANGZI]=10,[SZ_PAIGU]=11,
        [SZ_SHOUGU]=12,[SZ_YUNLUO]=13,[SZ_XIAOBO]=14};
    unsigned index=rows[id];
    const sz_modes *bank=&sz_struck[index];
    int rate=bank->decay*(kit?203-ring:212-ring);
    /* A glancing cymbal contact sustains the dispersed modes. */
    rate-=rim*54*((id==31)|(id==SZ_XIAOBO));
    /* Dagu: extend the open head above RING 95. Fade the extra sustain
     * across the first sixteen steps of hand damping. */
    if (id==27 && damp<16) rate-=(16-damp)*(1024+(ring>95?(ring-95)*12:0));
    /* Bangu: open skin rings between strokes. The hand on the
     * head brings back a short, dry sound at high damping. */
    if (id==28) {
        rate+=damp*3072;
        inc-=(inc>>11)*damp;
    }
    for (unsigned j=0;j<8;j++) {
        uint32_t r=bank->ratio[j];
        uint32_t base=(id==30 && j) || (id==SZ_XIAOLUO && j>=2)?unbent:inc;
        step[j]=(base>>10)<0x78000000u/r ? (base>>10)*r : 0;
        int weight=bank->amp[j];
        /* A side strike excites the same bell. Complementary
         * weights swap the main pitches without pitching the tail. */
        if (id==12 && j<2) {
            int side=(rim*101)>>7;
            weight=j?18+side:118-side;
        } else if (rim) weight=(weight*(j?128+(rim>>1):128-(rim*3>>2)))>>7;
        if (j && !(id==12 && j==1)) weight=(weight*(color+35+(osc_sine(j*pos*16777216u)>>10)))>>7;
        amp[j]=step[j] ? (weight*s->level[j])>>8 : 0;
        s->level[j]=sz_fall(s->level[j],(rate>>7)+(id==12 && j==1?6:j*bank->slope)+damp*9);
    }
    /* Head and wood instruments store two body resonances in Hz.
     * Keep those frequencies fixed when the main modes transpose.
     * The band limit above also tames the contact at extreme keys. */
    if ((index>=2 && index<=4) || index==7 || (index>=10 && index<=12)) {
        step[6]=bank->ratio[6]*97392u;
        step[7]=bank->ratio[7]*97392u;
    }
}

/* A repeated stroke is a control event. Keep its reset out of the
 * oscillator loop and decay calculations. */
static __attribute__((noinline)) void sz_restrike(sz_voice *s,int hit)
{
    s->clock=0;
    s->burst=26000;
    s->bright=29500;
    if (hit) {
        /* Keep clapper rolls clear as more of each stroke survives. */
        int attack=s->id==28?19300:27100;
        if (s->id==SZ_XIAOLUO) {
            attack=22400+(s->rng>>20);
            s->strike=(s->strike<<4)|(s->rng>>28);
        }
        for (unsigned j=0;j<8;j++) s->level[j]=attack+(s->rng>>20);
    } else s->level[0]=26000+(s->rng>>20);
}

/* Update both decay slopes once per control block. Fractional remainders
 * keep the quiet bridge response from stalling near zero. */
static __attribute__((noinline)) int sz_yang_gain(sz_voice *s,int pitch,int ring,int damp)
{
    int gain=(3*s->level[0]+s->level[1])>>2;
    int loss=128-ring;
    int slow=18+loss*loss/70+damp*9;
    int fast=98+loss*loss/35+damp*7+clamp((pitch-64*16)>>1,0,114);
    int residual=s->level[1]*slow+s->level[2];
    s->level[1]-=residual>>16;
    s->level[2]=residual&65535;
    int dec=s->level[0]*fast+s->level[3];
    s->level[0]-=dec>>16;
    s->level[3]=dec&65535;
    return gain;
}

/* Register-dependent resonances. A shared oscillator bank, separate excitation
 * laws for picks/hammers, bowed strings and air columns. No sampled audio. */
static __attribute__((noinline)) void sz_family(sz_voice *s,voice_t *v,int32_t *out,
        uint32_t n,const vmod_t *m,const int16_t *p,int tone)
{
    int id=s->id, pos=p[1], ring=p[3], roll=p[4], vib=p[5], tool=p[6], depth=s->technique;
    const sz_body *b=&sz_bodies[id];
    int pick=b->kind==SZ_PICK, bow=b->kind==SZ_BOW, hammer=id==11;
    int mix=id==6?depth+(depth==127):0, fan=id==10?depth:0;
    int damp=hammer?depth:(id==6?tool:0);
    int contact=256;
    if (!s->age) {
        s->level[3]=0;
        if (hammer) s->level[4]=-24;
        if (id==9) s->level[4]=0;
    }
    if (roll && v->gate) {
        unsigned period=8890u-51u*roll;
        /* The two sticks trade a little time within each pair. */
        if (hammer) period=(period*(256+s->level[4]))>>8;
        if (id==9) period+=s->level[4];
        if (s->clock>=period) {
            s->clock=0;
            s->burst=29300;
            s->bright=pick?31200:20700;
            s->level[0]=27500+(s->rng>>20);
            if (id==9) {
                /* Alternate the returning pick with the firmer downstroke. */
                int back=s->level[4]<=0;
                int shift=36+(int)((s->rng>>13)&63);
                s->level[4]=back?shift:-shift;
                if (back) {
                    s->level[0]-=3850;
                    s->bright-=4000;
                    s->burst-=5500;
                }
            }
            if (hammer) {
                s->level[1]+=(32767-s->level[1])>>1;
                s->level[4]=s->level[4]<0?-s->level[4]:-8-(int)(s->rng>>27);
                if (s->level[4]>0) s->level[0]-=2400;
            }
            s->level[3]=0;
        }
        unsigned left=period-s->clock;
        int low=pick?170:bow?104:36;
        contact=low+clamp((int)(left<s->clock?left:s->clock)/3,0,256-low);
    }
    int lfo=osc_sine(s->lfo), sway=osc_sine(s->slow);
    s->lfo+=n*(9739u*b->rate+((uint32_t)v->vel<<7));
    s->slow+=n*(80000u+pos*164u);
    s->drift+=(((int)(s->rng>>16)-32768)-s->drift)>>5;
    int delayed=(clamp(((int)s->age-2400)*4,0,32767)*vib)>>15;
    if (id==18) {
        /* Air vibrato builds after the pipe speaks. A slower breath
         * fluctuation changes its depth and timing independently. */
        int flow=osc_sine(s->phase[4]);
        s->phase[4]+=n*(49000u+v->vel*77u);
        s->lfo+=n*(uint32_t)(36200+vib*584+v->vel*146+flow+sway);
        delayed=(delayed*(256+(flow>>9)+(sway>>9)))>>8;
    }
    int bend=hammer?0:((lfo*delayed)>>(bow?13:14));
    bend+=(b->scoop*s->burst)>>13;
    int motion=0, flutter=0;
    if (!pick) {
        motion=((osc_sine(s->lfo+0x3e000000u)*delayed)>>15)+(sway>>10)+(s->drift>>8);
        bend+=s->drift>>7;
        if (id==23) {
            /* Deep breath pulses are slower and broader. Keep the
             * tongue independent, even while changing K2 mid-note. */
            int height=clamp((m->pitch16>>4)-71,0,12);
            s->lfo-=n*(uint32_t)(vib*1580+38300-height*2940-(sway>>1));
            s->phase[4]+=n*(3100000u+v->vel*730u+(sway*4));
            flutter=((32767-osc_sine(s->phase[4]))*tool)>>16;
            int push=(lfo*delayed)>>15;
            int weight=clamp(vib-65,0,62)*2;
            int width=256+((weight*(2+clamp(height,0,5)))>>1);
            bend+=(push*(width-256+(sway>>9)))>>7;
            motion+=(push*(128+weight))>>8;
        }
        if (id==25) {
            int open=(clamp((2400-lfo)>>4,0,256)*clamp(((int)s->age-3660)>>2,0,256)*depth)>>15;
            bend+=open*8;
            motion-=open>>2;
        }
    }
    if (bow || id==9 || id==18 || id==23)
        bend+=sz_slide(s->age,2880+pos*54,(2628*depth)>>7);
    uint32_t inc=m->inc+(m->inc>>14)*(uint32_t)bend;
    /* Follow the sounding pitch through a slide. At high breath
     * depth the balance of upper modes shifts with pressure too. */
    int index=m->pitch16;
    if (id==23) {
        int pressure=clamp(delayed-84,0,43);
        index+=((bend*18)>>10)+((motion*vib)>>10);
        index+=(pressure*clamp((m->pitch16>>4)-66,0,10))>>3;
    }
    int key=clamp(index-38*16,0,54*16-1);
    int zone=key>>5, frac=key&31;
    const uint8_t (*a)[10]=sz_colour[-sz_index[id]-1];
    int burst=s->burst>>8, shine=s->bright>>8;
    int color=tone-84+((int)v->vel-103)/2+(pos-60)/5;
    if (bow) color+=(tool-72)/2;
    if (hammer) color+=tool/3;
    /* Yueqin: use pick depth to separate a light brush from a
     * hard attack. Let the high partials fade before the string. */
    if (id==9) {
        color+=(tool-77)*3;
        /* A light touch should soften H4 and H5 in the top octave too. */
        int gentle=clamp(80-tool,0,24);
        color-=(gentle*clamp(index-72*16,0,96))>>5;
    }
    if (id==10) color+=(tool-60)/2;
    /* The attack radiates from the pick / bridge. The high group dies
     * first. In bowed and blown notes it grows as excitation stabilizes. */
    int edge=pick?shine+burst-78:motion/2-shine-burst/2-flutter/2;
    /* Keep the bridge audible after the initial pick transient. */
    if (id==9) edge=(edge*5)>>3;
    int tint=clamp(256+color+edge,54,372);
    /* A soft xiao is nearly sinusoidal. Breath pressure excites the
     * second and third modes. Taper them in the upper register. */
    int jet=256, speak=256;
    if (id==18) {
        /* The jet arrives before the column locks. Soft and low notes
         * take longer. Pulsed tonguing has its own contact envelope. */
        int speed=32+((v->vel*v->vel)>>7)+clamp((m->pitch16-960)>>3,0,32);
        speak=clamp(20+(((int)s->age*speed)>>10),20,256);
        int drive=clamp(((int)v->vel-76)*7+(tone-49)*2,0,256);
        int taper=clamp(256-(m->pitch16-71*16)*7,24,256);
        /* Keep pressure shading at moderate velocity, with a clearer
         * second register. Full pressure still reaches the old table. */
        int pressure=(drive*(96+((160*drive)>>8)))>>8;
        jet=(((pressure*taper)>>8)*speak)>>8;
    }
    /* Softer hammer strokes and high unison courses settle onto the
     * fundamental. Preserve the initial metallic attack and the bass. */
    int settle=0, second=27;
    if (hammer || mix) {
        int height=clamp((m->pitch16>>4)-(hammer?59:56),0,14);
        int light=clamp((110-(int)v->vel)*3,0,134);
        int tail=clamp(72-shine,0,72);
        settle=clamp(height*(hammer?7:13)+light+tail-burst,0,232);
        if (hammer) {
            /* After the bamboo strike, treble courses radiate a much
             * stronger fundamental. Retain the attack of the hard face. */
            int treble=clamp(m->pitch16-67*16,0,80);
            int released=clamp(36-shine-tool/10,0,36);
            settle=clamp(settle+((treble*released)>>5),0,248);
            second-=(clamp(treble,0,32)*clamp(36-shine,0,32))>>6;
        }
        if (mix) settle=(settle*mix)>>7;
    }
    int amp[10], freq=inc>>16;
    for (int j=0;j<10;j++) {
        int h=a[zone][j]*32+(a[zone+1][j]-a[zone][j])*frac;
        if (jet<256) {
            static const uint8_t quiet[10]={110,14,7,4,2,1,1,0,0,0};
            h+=((quiet[j]*32-h)*(256-jet))>>8;
            h=(h*speak)>>8;
        }
        if (mix) {
            const uint8_t (*d)[10]=sz_colour[-sz_index[NELEM(sz_bodies)+2]-1];
            int alt=d[zone][j]*32+(d[zone+1][j]-d[zone][j])*frac;
            h+=((alt-h)*mix)>>7;
        }
        if (settle) {
            int body=j==0?108:j==1?second:j==2?12:3;
            h+=((body*32-h)*settle)>>8;
        }
        int slope=j==0?256:j<3?(256+tint)/2:j<5?tint:clamp(2*tint-256,26,416);
        if (!v->gate && j>1) slope=(slope*(155+(m->envq15>>9)))>>8;
        if (fan && j!=1) slope=(slope*(256-2*fan))>>8;
        /* Fade each partial independently approaching Nyquist. */
        int limit=clamp((32000-freq*(j+1))>>4,0,256);
        amp[j]=(h*slope*limit+1048576)>>21;
    }
    if (fan) amp[1]+=((104-amp[1])*fan*clamp((32000-freq*2)>>4,0,256))>>15;
    int gain=pick?s->level[0]:clamp(21300+ring*63+motion*43-flutter*90,4000,32767);
    /* The fast string motion couples to the bridge first. A weaker,
     * slowly decaying component keeps ringing between hammer strokes. */
    if (hammer) gain=sz_yang_gain(s,m->pitch16,ring,damp);
    gain=(gain*contact)>>8;
    /* Retain mix levels of existing projects. Apply headroom limits
     * after the dynamic envelope so light strokes preserve their shape. */
    int trim=pick?(hammer?18:id==10?30:50):id==23?48:id==14 || id==17?68:95;
    gain+=(gain*trim)>>8;
    int band=b->band+(pos>>3);
    int noise=pick?((b->edge+((hammer)?tool:0))*burst)>>2:
        bow?240+tool*5+((burst*tool)>>3):
        (id==18?tool:44)*(id==18?16:7)+burst*7;
    if (id==18) {
        /* Air precedes the pitch. The remaining hiss follows pressure. */
        noise=tool*9+((tool*motion)>>5)+((tool*(256-speak))>>4)+burst*2;
    }
    if (hammer) noise+=((tool*shine)>>4);
    if (id==9) {
        /* Contact excites a short, higher band with a firm pick. */
        band+=tool>>1;
        noise+=((tool+32)*burst)>>1;
    }
    int drone=id==25?tool:0;
    uint32_t harmony=drone?pitch_inc(67*16):0;
    int cut=clamp(113+tone+(pos>>2),75,255);
    /* Unison choir. Independent beating of string fundamentals and an
     * upper stretched mode, with bamboo hardness on K2. */
    int pair=hammer?42+(vib>>2)-(clamp(78-shine,0,72)>>2):id==10?29:id==6?18:id==9?24:0;
    if (fan) pair=(pair*(128-fan))>>7;
    uint32_t delta=(inc>>14)*(hammer?24+(vib>>2):b->spread);
    uint32_t lower=inc-delta;
    if (hammer) lower+=delta>>2;
    int high=hammer && freq<9400?((24+vib/5)*shine)>>7:0;
    /* Slightly stretched third partial of the second string. On each
     * stroke the two courses excite the bridge out of phase. */
    if (id==9 && freq<8800) high=((8+(tool>>3))*shine)>>7;
    for (unsigned i=0;i<n;i++) {
        uint32_t ph=s->phase[0];
        s->phase[0]+=inc;
        int root=osc_sine(ph);
        int y=root*amp[0];
#define SZ_PART(j) y+=osc_sine(ph*((j)+1)+(j)*(j)*0x15555555u)*amp[j]
        SZ_PART(1); SZ_PART(2); SZ_PART(3); SZ_PART(4); SZ_PART(5);
        SZ_PART(6); SZ_PART(7); SZ_PART(8); SZ_PART(9);
#undef SZ_PART
        if (pair) {
            s->phase[1]+=inc+delta;
            s->phase[2]+=lower;
            int sides=((osc_sine(s->phase[1])+osc_sine(s->phase[2]))>>1)-root;
            y+=sides*((pair*amp[0])>>7);
            if (high) {
                s->phase[3]+=inc*3u+(inc>>8);
                y+=osc_sine(s->phase[3])*high;
            }
        }
        if (drone) {
            s->phase[7]+=harmony;
            y+=(osc_sine(s->phase[7])+(osc_sine(2u*s->phase[7])>>1))*(drone>>2);
        }
        s->rng=1664525u*s->rng+1013904223u;
        s->lp+=(s->bp*band)>>8;
        s->bp+=(((int)(s->rng>>16)-32768-s->lp-((s->bp*5)>>3))*band)>>8;
        int grain=clamp(s->bp,-60000,60000);
        /* Continuous bow friction follows the driven string. */
        if (bow) grain=(grain*(8192+clamp(y>>10,-10000,10000)))>>14;
        int sound=(y>>8)+((grain*noise)>>15);
        s->smooth+=((sound-s->smooth)*cut)>>8;
        int sample=(clamp(s->smooth,-32767,32767)*gain)>>15;
        out[i]+=voice_amp(clamp(sample,-32767,32767),m,i)*2;
    }
    if (pick && !hammer) {
        int loss=128-ring;
        int fall=34+loss*loss/35+damp*7;
        if (id==6) fall-=(mix*fall)>>9;
        if (id==9) fall-=(fall*tool)>>9;
        int dec=s->level[0]*fall+s->level[3];
        s->level[0]-=dec>>16;
        s->level[3]=dec&65535;
    }
    s->burst=sz_fall(s->burst,pick?(hammer?5100:3700):bow?1200:1660);
    s->bright=sz_fall(s->bright,pick?240+(128-ring)*4+damp*3:bow?490:670);
    if (s->age<65536) s->age+=n;
    if (s->clock<65536) s->clock+=n;
}

/* A harder stroke stretches the plate. Its central mode drops
 * rapidly at first, then follows the slower loss of tension.
 * The other modes keep the frequencies set by sz_strike. */
static __attribute__((noinline)) int sz_gong_pitch(const sz_voice *s,int vel,int force)
{
    int drive=(3*vel+force+2)>>2;
    int slow=s->bright;
    int fast=(slow*slow)>>15;
    fast=(fast*fast)>>15;
    fast=(fast*fast)>>15;
    int pull=clamp(drive-53,0,70);
    return ((slow*(200+drive*6)+fast*(pull*35))>>15)-232;
}

/* The midpoint of K2 favours the boss. At the far end the rim
 * takes over. Limit the upper modes from the actual plate pitch,
 * independent of the octave that triggered a kit pad. */
static __attribute__((noinline)) void sz_luo_contact(int *amp,int rim,uint32_t inc)
{
    int boss=128-__builtin_abs(128-rim*2);
    int low=128+((boss*108)>>7);
    int mid=128-((boss*80)>>7);
    int high=clamp((int)(inc>>19)-130,0,112);
    int top=(mid*(128-((high*112)>>7)))>>7;
    amp[0]=(amp[0]*low)>>7;
    amp[1]=(amp[1]*low)>>7;
    amp[2]=(amp[2]*mid)>>7;
    amp[3]=(amp[3]*mid)>>7;
    amp[4]=(amp[4]*(128-((boss*58)>>7)))>>7;
    amp[5]=(amp[5]*top)>>7;
    amp[6]=(amp[6]*top)>>7;
    amp[7]=(amp[7]*top)>>7;
}

/* Control rate. A short strike excites the rim or the plate. Decay,
 * pitch and the roll clock remain separate from the contact envelope. */
static __attribute__((noinline)) int sz_contact(const sz_voice *s,int *amp,
        int strength,int vel,int rim,int *airMix)
{
    unsigned id=s->id;
    int bo=id==31 || id==SZ_XIAOBO;
    if (id==30 || bo || id==SZ_XIAOLUO) {
        int spread=id==30 ? 177-(s->burst>>8) :
                   bo ? 145-(s->burst>>9) : 134-(s->burst>>9);
        for (unsigned j=2;j<8;j++) amp[j]=(amp[j]*spread)>>7;
    } else if (id!=12 && id!=13 && id!=SZ_PENGLING && id!=SZ_YUNLUO) {
        int impact=49+vel+(rim>>1);
        amp[6]=(amp[6]*impact)>>7;
        amp[7]=(amp[7]*impact)>>7;
    }
    /* Dagu: harder blows excite a brief noisy skin response after
     * contact. Keep the faster tension drop on its own envelope. */
    int contact=s->burst;
    if (id==27) contact+=((s->bright-contact)*(11+(vel>>2)))>>7;
    if (id==SZ_BANGZI || id==12 || id==SZ_PENGLING || id==SZ_YUNLUO)
        contact=(contact*(contact>>7))>>8;
    if (id==SZ_SHOUGU || id==SZ_TANGGU || id==SZ_PAIGU || id==13)
        contact+=((s->bright-contact)*(vel+rim))>>9;
    int grain=(strength*(contact>>7))>>9;
    /* Follow the sixth mode so K4 stops the diffuse sound too. */
    if (id==SZ_XIAOLUO) {
        grain+=(strength*(s->level[5]>>8))>>6;
        int boss=128-__builtin_abs(128-rim*2);
        grain=(grain*(128-((boss*76)>>7)))>>7;
        /* The lower plate mode speaks first. The higher partials
         * bloom as contact relaxes. Reset the timing with each roll. */
        int rise=clamp(((int)s->clock-1408)>>4,0,256);
        int drive=clamp(vel-40,0,72);
        int wash=(rise*(s->bright>>7))>>8;
        int body=160-((rise*(20+drive))>>8);
        amp[4]=(amp[4]*body)>>7;
        int edge=128+wash;
        amp[6]=(amp[6]*edge)>>7;
        amp[7]=(amp[7]*edge)>>7;
    }
    /* On a hard gong stroke the upper plate mode and its diffuse
     * band build after contact. Follow the damped mode on release. */
    if (id==30) {
        int wash=(6+clamp((int)vel-84,0,43))*(s->level[7]-s->burst);
        grain+=(strength*(s->bright>>8))>>9;
        grain+=wash>>7;
        if (amp[7]) amp[7]+=wash>>9;
    }
    /* Metal contact dies quickly. Let a quieter diffuse band follow
     * the plate modes, including on muted and repeated strokes. */
    if (bo) {
        /* Keep the diffuse metal sound coupled to a damped mode.
         * The faster contact widens the noise band on impact.
         * Worst product: (127*127) * (15+255) * (64+3*127). */
        int splash=(s->bright>>11)+(s->level[1]>>7);
        grain+=(strength*splash*(64+vel*3))>>16;
        /* The wash blooms after the initial contact. Use the gap
         * between the bright and slow modes even on a re-strike. */
        int wash=clamp((s->level[1]-s->bright)>>7,0,255);
        grain+=((strength>>2)*rim*wash)>>15;
        *airMix+=(s->bright>>9)+(((s->bright-4096)*rim)>>15);
        grain=clamp(grain,0,31000);
    }
    if (id==29 || id==SZ_BANGZI) grain+=(strength*(s->level[2]>>8))>>10;
    if (id==28) grain=(strength*(s->level[0]>>7))>>8;
    if (bo) grain=(grain*(128-(s->burst>>9)))>>7;
    return grain;
}

static __attribute__((noinline)) void sz_cycles(sz_voice *s,voice_t *v,int32_t *out,
        uint32_t n,const vmod_t *m,const int16_t *p,int tone,uint32_t inc,int kit)
{
    unsigned id=s->id,j,i;
    const sz_body *b=&sz_bodies[id];
    int pick=b->kind==SZ_PICK, hit=b->kind==SZ_HIT;
    int pos=p[1], ring=p[3], trem=p[4], vib=p[5], air=p[6];
    int tool=air;
    /* K3 on these instruments has a dedicated gesture. Retain the
     * original amount of attack noise with the gesture turned off. */
    static const uint8_t attack[NELEM(sz_bodies)]={[0]=91,[2]=53,[4]=58,[5]=102,[6]=68,[7]=88,
        [8]=64,[11]=87,[19]=48,[23]=75,[24]=72,[25]=43,[26]=59};
    if (attack[id]) air=attack[id];
    int depth=s->technique;
    int bow=b->kind==SZ_BOW;
    int wind=!pick && !hit && !bow;
    int fan=(id==4 || id==SZ_MATOU || id==SZ_DUXIAN)?depth:0;
    int sweep=(id==7) ? depth : 0;
    int qin_slide=(id==4 || id==SZ_DUXIAN) ? trem : 0;
    if (id==4 && !s->age)
        s->strike=(qin_slide && !fan) ? clamp(tool-96,0,31) : 0;
    int roll=(!qin_slide && trem && v->gate);
    unsigned period=8890-trem*51;
    if (id==SZ_XIAOLUO) {
        /* The nibbles hold offsets in control blocks. Taking their
         * difference keeps successive strokes close to the roll grid. */
        if (!s->age) s->strike=0x88;
        period+=((s->strike&15)-(s->strike>>4))*CTL;
    }
    if (roll && s->clock>=period) sz_restrike(s,hit);
    int damp=hit ? depth : (id==7 ? tool : 0);
    if (damp) ring=(ring*(128-damp))>>7;
    int rim=hit ? vib : 0;
    /* Capture the mallet position on contact, including roll strokes.
     * Turning K2 prepares the next strike without retuning a ringing bell. */
    if (id==12) {
        if (!s->age || (roll && !s->clock)) s->strike=rim;
        rim=s->strike;
    }
    if (hit) { pos=clamp(pos+(rim>>1),0,127); tone=clamp(tone+(rim>>2),0,127); vib=0; }
    if (id==4) { ring=clamp(ring-(tool>>2),0,127); tone=clamp(tone+(tool>>2)-clamp(tool-38,0,89),0,127); }
    if (id==8) pos=clamp(pos+(tool>>1),0,127);
    if (bow) tone=clamp(tone+((air-70)>>1),0,127);
    trem=0;
    int lfo=osc_sine(s->lfo);
    s->lfo+=9739u*b->rate*n;
    s->slow+=3021u*b->rate*n;
    int onset=clamp(((int)s->age-2700)*5,0,32767);
    s->drift+=(((int)(s->rng>>16)-32768)-s->drift)>>5;
    int bend=(b->scoop*s->burst)>>12;
    bend+=((((lfo*vib)>>12)*onset)>>15);
    if (!hit && !pick) {
        bend+=(s->drift*air)>>13;
        /* A slow fluctuation of bow pressure or the air column changes
         * pitch, spectral balance and loudness together. */
        bend+=((osc_sine(s->slow)*vib)>>16);
    }
    bend+=sz_gesture_pitch(s,id,qin_slide,depth,pos,lfo);
    bend+=sz_attack(s,id,vib);
    if (id==30) bend+=sz_gong_pitch(s,v->vel,tool);
    /* Light taps settle close to the played note. Stronger strokes
     * approach it from below while the upper modes stay in place. */
    if (id==SZ_XIAOLUO) {
        /* A light tap gives little initial deflection. The quick
         * rebound and the slower approach to pitch share the drive. */
        int drive=clamp((int)v->vel-40,0,87);
        /* Scale K3 with the strike so a very soft tap stays level. */
        int pull=(drive*(442+tool))>>5;
        bend+=25-((s->bright*pull+s->burst*drive*34)>>15);
    }
    if (id==4) {
        /* Let the pitch settle before the left hand starts to rock.
         * Reduce regular vibrato under a lightly touched harmonic. */
        int rock=(osc_sine(s->slow*3u)*vib)>>14;
        bend+=((rock*onset)>>15);
        bend-=((((lfo*vib)>>12)*onset)>>15)*fan/160;
    }
    uint32_t unbent=inc;
    inc+=(inc>>14)*(uint32_t)bend;
    uint32_t step[8];
    int amp[8];
    step[0]=inc;
    step[1]=inc+(inc>>14)*b->spread;
    unsigned half=s->zone>=3;
    unsigned off=half ? 774+(s->zone-3)*130 : s->zone*258;
    unsigned stride=half?65:129;
    const int8_t *soft=sz_wave[sz_index[id]]+off,*hard=soft+stride;
    const int8_t *alt=sz_touch+(off>>1);
    int blend=fan;
    int color=clamp(tone+(int)v->vel/3-34+(pos-64)/5,0,127);
    int mix=pick ? (color*(s->bright+3600))>>14 :
        color*2-((s->burst*(b->kind==SZ_BOW?120:75))>>15)+((lfo*trem)>>15);
    if (id==8) mix+=tool>>1;
    if (!pick && !hit) mix+=((lfo*vib)>>16)+(s->drift>>8);
    mix=clamp(mix,0,256);
    if (id==4) {
        sz_qin(s,v,out,n,m,inc,pos,tone,ring,qin_slide,tool,fan,mix,soft);
        return;
    }
    int damping=128-ring;
    int fall=22+damping*damping/36+(int)v->note/4;
    if (id==SZ_DUXIAN) fall=(fall*3)>>2;
    if (damp) fall+=damp*6;
    /* The four strings start a fourth, fifth and octave above
     * the played root. Keep all four inside one allocator voice. */
    unsigned gap=192+pos*5;
    int sweep_gain[3]={0};
    if (sweep) {
        static const uint16_t ratio[3]={5468,6137,8192};
        for (j=0;j<3;j++) {
            uint32_t off=(j+1)*gap;
            step[j+1]=(inc>>12)*ratio[j];
            int elapsed=(int)(roll && v->gate?s->clock:s->age)-(int)off;
            if (elapsed>0 && step[j+1]<0x77000000u) {
                sweep_gain[j]=clamp(elapsed>>1,0,112)+(int)j*clamp(elapsed>>4,0,10);
                sweep_gain[j]=(sweep_gain[j]*sweep)>>7;
                if (elapsed<CTL) s->burst=29000;
            }
        }
    }
    int drone=id==35 || id==41 || id==SZ_ZHONGSHENG?depth:0;
    uint32_t harmony=inc+(inc>>1);
    if (inc>0x48000000u) drone=0;
    if (hit) {
        int edge=id==SZ_XIAOLUO?clamp(2*rim-127,0,127):rim;
        sz_strike(s,step,amp,inc,unbent,kit,ring,edge,pos,color,damp);
        if (id==SZ_XIAOLUO) sz_luo_contact(amp,rim,unbent);
    }
    /* Bring out the stick outside the middle of the dagu skin.
     * At full K3 the noise gain stays below 32768. */
    if (id==27 && rim>64) air=(air*rim)>>6;
    int strength=air*b->edge;
    if (id==8) strength+=tool*44;
    if (fan) strength=(strength*(256-fan*2))>>8;
    /* Continuous noise component per family, from pick to reed. */
    static const uint8_t noise_shift[][2]={{9,16},{10,3},{10,2},{10,4},{9,16},{9,16}};
    int airMix=16;
    int grain=hit ? sz_contact(s,amp,strength,v->vel,rim,&airMix) :
        ((strength*(s->burst>>7))>>noise_shift[b->kind][0])+(strength>>noise_shift[b->kind][1]);
    int gain=32767;
    if ((id==19 || id==24) && tool)
        gain-=((32767-osc_sine(s->lfo*5u))*tool)>>9;
    if (id==21 && depth) gain-=((32767-osc_sine(s->lfo*3u))*depth)>>9;
    int level=pick?s->level[0]:(hit?32767:23200+ring*72);
    int band=b->band+(pos>>3);
    int bo=id==31 || id==SZ_XIAOBO;
    if (bo) band-=(rim>>3);
    int dbl=24;
    /* A second, stretched string mode beats against the third partial.
     * The wooden soundboard rings at the same pitch across the keyboard. */
    uint32_t third=inc<0x28aaaaaau ? inc*3u+(inc>>8) : 0;
    int body=(s->bright*1600)>>15;
    int resonance=(s->bright*2100)>>15;
    if (hit) level=(level*(70+(tool>>1)))>>7;
    /* Longer metal and clapper tails need headroom inside the kit. */
    if (bo) level=(level*(148-(rim>>1)))>>8;
    if (id==28) level=(level*141)>>8;
    if (roll) {
        unsigned remain=period-s->clock;
        int edge=bow?1152:wind?896:256;
        int ramp=clamp((int)(remain<s->clock?remain:s->clock),0,edge);
        /* Keep the plate ringing between strokes of a small gong roll. */
        int floor=bow?100:wind?20:id==SZ_XIAOLUO?184:0;
        level=(level*(floor+(256-floor)*ramp/edge))>>8;
    }
    if (!pick && !hit) level+=((lfo*vib)>>11)+(s->drift>>3);
    int cutoff=clamp(34+tone*2,30,255);
    for (i=0;i<n;i++) {
        uint32_t ph=s->phase[0];
        s->rng=1664525u*s->rng+1013904223u;
        int noise=(int)(s->rng>>16)-32768;
        /* Damped band-pass: excited by pick, bow hair, air jet, or stick. */
        s->lp+=(s->bp*band)>>8;
        s->bp+=((noise-s->lp-((s->bp*5)>>3))*band)>>8;
        s->hiss+=(noise-s->hiss)>>2;
        int texture=s->bp>>1, y;
        if (hit) {
            y=0;
            for (j=0;j<8;j++) {
                y+=(osc_sine(s->phase[j])*amp[j])>>15;
                s->phase[j]+=step[j];
            }
            if (bo) texture=s->bp+(((noise-s->hiss)*airMix+s->bp*rim)>>7);
            if (id==28) texture+=((noise-s->hiss)*5)>>4;
            if (id==30 || bo || id==SZ_XIAOLUO) y+=((y>>1)*(s->hiss>>2))>>15;
        } else {
            int a=sz_read(soft,ph,half), c=sz_read(hard,ph,half);
            y=a+(((c-a)*mix)>>8);
            if (sweep) {
                int chord=y*(256-sweep);
                /* Three extra strings with fixed indices. */
#define SZ_STRUM(j) do { \
    if (sweep_gain[j]) { \
        uint32_t u=s->phase[(j)+1]; \
        int part=step[(j)+1]<0x0b000000u ? sz_read(hard,u,half) : osc_sine(u)>>1; \
        chord+=part*sweep_gain[j]; \
        s->phase[(j)+1]+=step[(j)+1]; \
    } \
} while (0)
                SZ_STRUM(0); SZ_STRUM(1); SZ_STRUM(2);
#undef SZ_STRUM
                y=chord>>8;
            } else if (pick) {
                int other=sz_read(hard,s->phase[1],half);
                y+=((other-c)*dbl)>>8;
                s->phase[1]+=step[1];
                if (third) y+=(osc_sine(s->phase[2])*resonance)>>15;
                s->phase[2]+=third;
                y+=(osc_sine(s->phase[3])*body)>>15;
                s->phase[3]+=26600000u;
            } else {
                /* Pitch-locked rasp and membrane buzz. */
                if (b->kind==SZ_BOW) texture=(texture*(y>>2))>>13;
                if (drone) {
                    y+=(osc_sine(s->phase[4])*drone)>>9;
                    s->phase[4]+=harmony;
                }
            }
            if (inc>0x0b000000u) {
                int pure=osc_sine(ph)>>1;
                y+=((pure-y)*clamp((int)(inc>>20)-176,0,256))>>8;
            }
            s->phase[0]+=inc;
        }
        y+=(clamp(texture,-64000,64000)*grain)>>15;
        if (blend) {
            int a=sz_read(alt,ph,half);
            y+=((a-y)*(blend+(blend==127)))>>7;
        }
        s->smooth+=((y-s->smooth)*cutoff)>>8;
        y=(clamp(s->smooth,-32767,32767)*level)>>15;
        out[i]+=voice_amp((y*gain)>>15,m,i)*2;
    }
    s->age=s->age<65536?s->age+n:s->age;
    if (s->clock<65536) s->clock+=n;
    if (pick) s->level[0]=sz_fall(s->level[0],fall);
    s->burst=sz_fall(s->burst,pick?3600:hit?2400:b->kind==SZ_BOW?1090:1780);
    s->bright=sz_fall(s->bright,id==30?88:bo?1120+damp*10:id==SZ_XIAOLUO?285:310+damping*4);
}
/* One chromatic octave, repeated from every C. Model indices are
 * local to this bank. The second field is the fixed sounding pitch.
 * Share this map with the performance view so its label follows audio. */
typedef struct { uint8_t model, pitch; } sz_pad;
static const sz_pad sz_kit[] = {
    {27,35}, {28,93}, {29,76}, {30,55}, {31,72},  /* C through E */
    {SZ_TANGGU,62}, {SZ_BANGZI,89}, {SZ_PAIGU,55}, {SZ_XIAOLUO,76},
    {SZ_SHOUGU,72}, {SZ_PENGLING,98}, {12,85}
};
_Static_assert(NELEM(sz_kit)==12,"one pad per semitone");
static inline const sz_pad *sz_kit_pad(unsigned note)
{
    return &sz_kit[note%12u];
}

static __attribute__((noinline)) void sz_restart(sz_voice *s, voice_t *v, int32_t *out,
    uint32_t n, const vmod_t *m, unsigned id, int gesture)
{
    s->id=id;
    s->technique=gesture;
    s->age=s->clock=s->lfo=s->slow=0;
    s->lp=s->bp=s->hiss=s->drift=s->smooth=0;
    s->rng=v->age*2654435761u+v->note*97u+1u;
    s->burst=s->bright=32767;
    s->fade=0;
    if (m->amp0) {
        /* The envelope survived a retrigger, but the oscillators and
         * filters restart. Taper only this voice's last sample over
         * one block while the new attack rises from zero. */
        int32_t last=s->last, tail=last*CTL;
        for (uint32_t i=0;i<n;i++,tail-=last)
            out[i]+=tail>>CTL_LOG2;
        s->fade=8;
        /* A moving string needs less bow noise than a cold attack. */
        if (sz_bodies[id].kind==SZ_BOW) s->burst=14336;
    }
    int key=m->pitch16>>4;
    s->zone=(key>=60)+(key>=71)+(key>=82)+(key>=93);
    for (unsigned j=0;j<8;j++) {
        s->phase[j]=0;
        s->level[j]=32767;
    }
}

static void sz_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p=t->p+P_E0;
    uint32_t id=(uint32_t)p[0]%NELEM(sz_bodies), inc=m->inc;
    sz_voice *s=sz_slot(t,v);
    int tone=clamp(p[2]+(m->cutoff>>8),0,127);
    int morph=p[7];
    int kit=id==3;
    int gesture=morph;
    if (kit) {
        const sz_pad *pad=sz_kit_pad(v->note);
        id=pad->model;
        inc=pitch_inc(pad->pitch*16);
    }
    int32_t mixed=out[n-1];
    if (s->id!=id) sz_restart(s,v,out,n,m,id,gesture);
    s->technique+=clamp(gesture-s->technique,-6,6);
    vmod_t attack;
    if (s->fade) {
        /* Keep the leading edge of plucks and strikes (one block).
         * Bows and winds take eight blocks, about 6 ms, to re-engage. */
        int kind=sz_bodies[id].kind;
        attack=*m;
        attack.amp0=(m->amp0*(8-s->fade))>>3;
        s->fade-=(kind==SZ_PICK || kind==SZ_HIT)?8:1;
        attack.amp1=(m->amp1*(8-s->fade))>>3;
        m=&attack;
    }
    if (id==1)
        sz_erhu(s,v,out,n,m,p,tone);
    else if (sz_index[id]<0)
        sz_family(s,v,out,n,m,p,tone);
    else if (id==2 || id==22 || id==26)
        sz_wind(s,v,out,n,m,p,tone);
    else if (id==0 || id==5)
        sz_pluck(s,v,out,n,m,p,tone);
    else
        sz_cycles(s,v,out,n,m,p,tone,inc,kit);
    s->last=out[n-1]-mixed;
}
/* Instrument, position, brilliance, ring, tremolo, vibrato, excitation,
 * technique depth, attack, release. ASCII names for editor MIDI. */
/* ((Coracle 1.4.6) each with its type, for PRESETS' LIST: SZ_TAG */
#define SZ(n,id,p,b,d,t,v,a,m,r,l,tg) \
    {n,{id,p,b,d,t,v,a,m},{r,90,127,l},0,0,FX(0,(m)/5,(m)/4,15+(m)/5),.tag=tg}
static const preset_t sz_bank[] = {
    SZ("GUZHENG",0,74,106,92,0,0,0,0,0,98,PT_PLUCK),
    SZ("ERHU",1,82,97,86,0,50,78,0,51,60,PT_LEAD),
    SZ("ZHUDI",2,57,91,85,0,25,0,0,38,47,PT_LEAD),
    SZ("MIN KIT",3,34,96,75,0,0,98,0,0,100,PT_DRUM),
    SZ("GUQIN",4,108,46,115,0,6,0,0,3,106,PT_PLUCK),
    SZ("PIPA",5,34,119,58,0,0,0,0,0,76,PT_PLUCK),
    SZ("RUAN",6,105,63,77,0,0,0,0,0,81,PT_PLUCK),
    SZ("LIUQIN",7,26,124,51,0,0,0,0,0,41,PT_PLUCK),
    SZ("SANXIAN",8,48,103,64,0,3,0,0,0,43,PT_PLUCK),
    SZ("YUEQIN",9,57,87,28,0,0,84,0,0,39,PT_PLUCK),
    SZ("KONGHOU",10,99,82,118,0,0,38,0,7,106,PT_PLUCK),
    SZ("YANGQIN",11,27,95,87,0,0,0,0,0,92,PT_PLUCK),
    SZ("BIANZHONG",12,42,77,102,0,0,36,0,0,100,PT_DRUM),
    SZ("BIANQING",13,73,88,75,0,0,57,0,0,70,PT_DRUM),
    SZ("GAOHU",14,98,102,98,0,46,68,0,21,35,PT_LEAD),
    SZ("ZHONGHU",15,65,58,82,0,62,81,0,35,46,PT_LEAD),
    SZ("BANHU",16,108,108,91,0,37,86,0,14,33,PT_LEAD),
    SZ("JINGHU",17,34,112,79,0,64,69,0,9,29,PT_LEAD),
    SZ("DONGXIAO",18,44,49,62,0,28,90,0,40,51,PT_LEAD),
    SZ("DONGDI",19,69,90,80,0,23,0,0,13,52,PT_LEAD),
    SZ("XUN",20,16,42,49,0,12,54,0,32,48,PT_LEAD),
    SZ("PAIXIAO",21,84,77,41,0,14,110,0,10,34,PT_LEAD),
    SZ("SHENG",22,28,65,105,0,4,28,0,24,49,PT_LEAD),
    SZ("SUONA",23,106,118,92,0,72,0,0,8,31,PT_LEAD),
    SZ("GUANZI",24,47,102,75,0,36,0,0,12,28,PT_LEAD),
    SZ("HULUSI",25,29,59,86,0,22,0,0,25,45,PT_LEAD),
    SZ("BAWU",26,39,67,67,0,43,0,0,18,41,PT_LEAD),
    SZ("DAGU",27,96,82,78,0,0,78,0,0,82,PT_DRUM),
    SZ("BANGU",28,27,97,73,0,0,117,0,0,32,PT_DRUM),
    SZ("MUYU",29,62,88,77,0,0,58,0,0,28,PT_DRUM),
    SZ("DALUO",30,28,101,98,0,0,73,0,1,106,PT_DRUM),
    SZ("BO",31,31,112,76,0,0,113,0,0,97,PT_DRUM),
    SZ("DUXIANQIN",SZ_DUXIAN,71,91,107,0,15,53,0,1,96,PT_PLUCK),
    SZ("BASS RAWAP",SZ_RAWAP,65,108,72,0,0,93,0,0,70,PT_PLUCK),
    SZ("XIAO BILI",SZ_BILI,73,90,84,0,46,80,0,18,59,PT_LEAD),
    SZ("BASS SHENG",SZ_BASS_SHENG,62,62,98,0,6,47,0,51,74,PT_LEAD),
    SZ("PENGLING",SZ_PENGLING,51,86,96,0,0,63,0,0,99,PT_DRUM),
    SZ("BANGZI",SZ_BANGZI,48,92,54,0,0,104,0,0,43,PT_DRUM),
    SZ("PAIGU",SZ_PAIGU,58,91,78,0,0,91,0,0,74,PT_DRUM),
    SZ("MATOUQIN",SZ_MATOU,66,75,106,0,30,69,0,56,71,PT_LEAD),
    SZ("ZHUIHU",SZ_ZHUI,75,89,85,0,58,64,0,39,56,PT_LEAD),
    SZ("LUSHENG",SZ_LUSHENG,49,91,95,0,5,30,0,40,54,PT_LEAD),
    SZ("TANGGU",SZ_TANGGU,38,99,81,0,0,86,0,0,77,PT_DRUM),
    SZ("XIAOLUO",SZ_XIAOLUO,31,111,87,0,0,93,0,0,97,PT_DRUM),
    SZ("SHOUGU",SZ_SHOUGU,44,86,66,0,0,92,0,0,72,PT_DRUM),
    SZ("YUNLUO",SZ_YUNLUO,46,92,94,0,0,58,0,0,98,PT_DRUM),
    SZ("DAHU",SZ_DAHU,60,64,84,0,52,78,0,44,52,PT_LEAD),
    SZ("RAWAP",SZ_MINRAWAP,58,112,72,0,0,96,0,0,62,PT_PLUCK),
    SZ("YEHU",SZ_YEHU,62,60,84,0,56,70,0,30,44,PT_LEAD),
    SZ("ERXIAN",SZ_ERXIAN,84,104,88,0,48,82,0,16,34,PT_LEAD),
    SZ("XIAOBO",SZ_XIAOBO,34,116,70,0,0,108,0,0,90,PT_DRUM),
    SZ("ALTO SHENG",SZ_ZHONGSHENG,56,70,100,0,5,40,0,42,64,PT_LEAD)
};
#undef SZ
static const char *const sz_names[] = {
    "ZHENG","ERHU","ZHUDI","KIT","QIN","PIPA","RUAN","LIUQ",
    "SANX","YUEQ","KONGH","YANGQ","BZHNG","BQING","GAOHU","ZHU",
    "BANHU","JINGH","XIAO","DONGDI","XUN","PAIX","SHENG","SUONA",
    "GUAN","HULU","BAWU","DAGU","BANGU","MUYU","LUO","BO",
    "DUXIAN","BRAWAP","BILI","BSHENG","PENGLING","BANGZI","PAIGU",
    "MATOU","ZHUI","LUSH","TANG","XLUO","SHOUGU",
    "YUNLUO","DAHU","RAWAP","YEHU","ERXIAN","XBO","ASHENG"
};
_Static_assert(NELEM(sz_names)==NELEM(sz_bodies) && NELEM(sz_zh)==NELEM(sz_bank)
               && NELEM(sz_bank)==NELEM(sz_names),"instrument count");
static const char *sz_active_name(const track_t *t)
{
    int id=t->p[P_E0], value=t->p[P_E7];
    if (id==2 && (value==0 || value==127)) return value?SZ_TX_QU:SZ_TX_BANG;
    if (id==6 && (value==0 || value==127)) return value?SZ_TX_DA:SZ_TX_ZHONG;
    return sz_zh[(uint32_t)id%NELEM(sz_zh)];
}
/* The full name of a model. The narrow places show sz_zh. */
static const char *sz_full(uint32_t id)
{
    id%=NELEM(sz_zh);
    for (uint32_t i=0;i<NELEM(sz_wide);i++)
        if (sz_wide[i].slot==id) return sz_wide[i].name;
    return sz_zh[id];
}
static const char *sz_wide_name(const track_t *t)
{
    uint32_t id=(uint32_t)t->p[P_E0]%NELEM(sz_zh);
    const char *name=sz_active_name(t);
    return name==sz_zh[id] ? sz_full(id) : name;
}
static const param_desc_t *sz_desc(const track_t *t, uint32_t k)
{
    unsigned id=(uint32_t)t->p[P_E0]%NELEM(sz_bodies);
    static const param_desc_t inst={"INST",sz_zh,0,NELEM(sz_zh)-1,0,F_ENUM,0};
    enum { YAO,LUN,FAN,HUA,ROU,SAO,CHAN,QI,GUA,YIN,AN,JIAO,MEN,QIN,GUN,TAN,LUNY,
           ZHU,FZ,ZHI,BO,GONG,YA,TU,SHE,DI,AIR,FU,HE,BIAN,LI,DIAN,TREM };
#define TECH(x) [x]={SZ_TX_##x,0,0,127,0,F_PCT,0}
    static const param_desc_t controls[]={
        TECH(YAO),TECH(LUN),TECH(FAN),TECH(HUA),TECH(ROU),TECH(SAO),TECH(CHAN),TECH(QI),
        TECH(GUA),TECH(YIN),TECH(AN),TECH(JIAO),TECH(MEN),TECH(QIN),TECH(GUN),TECH(TAN),
        TECH(LUNY),TECH(ZHU),TECH(FZ),TECH(ZHI),TECH(BO),TECH(GONG),TECH(YA),TECH(TU),
        TECH(SHE),TECH(DI),TECH(AIR),TECH(FU),TECH(HE),TECH(BIAN),TECH(LI),TECH(DIAN),TECH(TREM)
    };
#undef TECH
    if (!k) return &inst;
    if (k<4 || k>7) return 0;
    unsigned kind=sz_bodies[id].kind;
    if (k==4) {
        if (kind==SZ_BOW) return &controls[GONG];
        if (kind==SZ_REED || kind==SZ_AIR) return &controls[TU];
        return &controls[id==0?YAO:id==4 || id==32?HUA:id==11?LUNY:
                         id==5 || id==6 || id==7 || id==9?LUN:GUN];
    }
    if (kind==SZ_KIT || kind==SZ_HIT)
        return &controls[k==7?ZHI:k==6?LI:id==27 || id==28 || id==38 || id==42 || id==44?BIAN:DIAN];
    if (k==5) return &controls[id==4?YIN:id==11?ZHU:kind==SZ_BOW || kind==SZ_PICK?ROU:QI];
    if (k==6) return &controls[id==0?GUA:id==4?AN:id==5?JIAO:id==6 || id==7?MEN:
        id==8?TAN:id==11?FZ:kind==SZ_PICK?BO:kind==SZ_BOW?YA:id==25?FU:id==26?HUA:
        id==2 || id==19 || id==23 || id==24?SHE:AIR];
    return &controls[id==0 || id==4 || id==10 || id==32 || id==39?FAN:
        id==5 || id==7?SAO:id==6?QIN:id==2?DI:id==25 || id==26?CHAN:
        id==22 || id==35 || id==41 || id==SZ_ZHONGSHENG?HE:id==11?ZHI:id==21?TREM:HUA];
}
static const engine_t ENG_SIZHU = {
    .name="SIZHU", .page_title={"BODY","PLAY"},
    .edit={
        {"INST",sz_names,0,NELEM(sz_names)-1,0,F_ENUM,0}, {"POS",0,0,127,74,F_PCT,0},
        {"TONE",0,0,127,104,F_PCT,0}, {"RING",0,0,127,89,F_PCT,0},
        {"TREM",0,0,127,0,F_PCT,0}, {"VIB",0,0,127,0,F_PCT,0},
        {"AIR",0,0,127,78,F_PCT,0}, {"MORPH",0,0,127,0,F_PCT,0}
    },
    .presets=sz_bank, .npresets=NELEM(sz_bank),
    .desc=sz_desc, .note_on=sz_start, .render=sz_render, .knob={P_E4,P_E5,P_E6,P_E7},
};
