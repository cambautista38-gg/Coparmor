// CopArmor 64 - Chalecos antibalas para policias / SWAT / FBI en GTA SA Android 2.10 (arm64) con AML.
// Direcciones/offsets sacados del libGTASA.so (arm64) v2.10 que envio el usuario.
#include <mod/amlmod.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <dlfcn.h>
#include <android/log.h>
#include <stdio.h>
#include <stdarg.h>
#include <unordered_map>

#define TAG "CopArmor"
static int g_logLines = 0;
static void LOGI(const char* fmt, ...)
{
    char buf[512]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    __android_log_print(ANDROID_LOG_INFO, TAG, "%s", buf);
    if (g_logLines < 300) {
        const char* paths[2] = { "/storage/emulated/0/Android_unprotected/data/com.rockstargames.gtasa/CopArmor.log",
                                 "/storage/emulated/0/Android/data/com.rockstargames.gtasa/files/CopArmor.log" };
        for (int i = 0; i < 2; ++i) { FILE* f = fopen(paths[i], "a"); if (f) { fprintf(f, "%s\n", buf); fclose(f); ++g_logLines; break; } }
    }
}
// Cuadritos de depuracion en pantalla (1 = activados, 0 = apagados)
static const int DEBUG_HUD = 1;
static int dbgCtorCalls = 0, dbgArmored = 0, dbgLastLvl = -1, dbgBreaks = 0;

MYMOD(net.copamor.gtasa, CopArmor, 1.0, user)

// ---------------- Ajustes (cambialos y recompila) ----------------
// Probabilidad de que un policia nuevo salga con chaleco, segun estrellas 0..6
static const float CHANCE[7] = { 0.00f, 0.25f, 0.50f, 0.75f, 1.00f, 1.00f, 1.00f };
// Armadura que recibe segun estrellas 0..6 (1 y 2 estrellas = 50, no completa)
static const float ARMOUR[7] = { 0.f, 50.f, 50.f, 100.f, 150.f, 200.f, 300.f };
// Tipos de policia afectados: 0..5 (ciudad, moto, sheriff, SWAT, SWAT, FBI). 6 = ejercito (no).
static const int MAX_COP_TYPE = 5;
static const unsigned ICON_MS = 1600;   // cuanto dura el icono en pantalla
// -----------------------------------------------------------------

// Offsets (arm64 v2.10)
static const int OFF_PED_ARMOUR   = 0x6b4;  // float CPed::m_fArmour
static const int OFF_PED_MATRIX   = 0x18;   // CMatrix* ; pos en matrix+0x30, si no hay matrix pos en +0x8
static const int OFF_COP_TYPE     = 0x988;  // eCopType dentro de CCopPed
static const int OFF_WANTED_LEVEL = 0x2c;   // CWanted::m_nWantedLevel
static const uintptr_t RVA_CALCSCREEN = 0x6e9df8; // CSprite::CalcScreenCoors(RwV3d const&, RwV3d*, float*, float*, bool, bool)
static const uintptr_t RVA_TIMER_MS   = 0xbdc558; // CTimer::m_snTimeInMilliseconds

struct CVec3 { float x, y, z; };
struct CRect { float left, bottom, right, top; };
struct CRGBA { uint8_t r, g, b, a; };

typedef void* (*FindPlayerWanted_t)(int);
typedef void  (*DrawRect_t)(const CRect&, const CRGBA&);
typedef bool  (*CalcScreen_t)(const CVec3&, CVec3*, float*, float*, bool, bool);

static uintptr_t pGTASA = 0;
static void*     hGTASA = nullptr;
static FindPlayerWanted_t FindPlayerWanted = nullptr;
static DrawRect_t         DrawRect = nullptr;
static CalcScreen_t       CalcScreen = nullptr;
static uintptr_t          copVtbl = 0;
static void* Sym(const char* n) { return (void*)aml->GetSym(hGTASA, n); }

struct BreakEvt { CVec3 pos; uint32_t t0; bool active; };
static BreakEvt evts[8];
static int evtNext = 0;
static std::unordered_map<void*, float> armMap;   // armadura anterior de cada policia
static void PushBreak(void* ped)
{
    char* m = *(char**)((char*)ped + OFF_PED_MATRIX);
    const float* p = m ? (const float*)(m + 0x30) : (const float*)((char*)ped + 0x8);
    BreakEvt& e = evts[evtNext++ & 7];
    e.pos = { p[0], p[1], p[2] + 1.35f };
    e.t0 = *(volatile uint32_t*)(pGTASA + RVA_TIMER_MS);
    e.active = true;
    ++dbgBreaks;
    LOGI("chaleco roto en %.1f %.1f %.1f", e.pos.x, e.pos.y, e.pos.z);
}

// ---------- Hook 1: constructor de CCopPed ----------
static void* (*CCopPed_ctor)(void* self, int copType) = nullptr;
static void* CCopPed_ctor_hook(void* self, int copType)
{
    void* r = CCopPed_ctor(self, copType);
    ++dbgCtorCalls;
    if (copType >= 0 && copType <= MAX_COP_TYPE && FindPlayerWanted) {
        void* w = FindPlayerWanted(-1);
        if (w) {
            int lvl = *(int*)((char*)w + OFF_WANTED_LEVEL);
            dbgLastLvl = lvl;
            if (lvl < 0) lvl = 0; if (lvl > 6) lvl = 6;
            bool give = CHANCE[lvl] > 0.f && (rand() % 1000) < (int)(CHANCE[lvl] * 1000.f);
            if (give) { *(float*)((char*)self + OFF_PED_ARMOUR) = ARMOUR[lvl]; ++dbgArmored; }
            LOGI("cop creado tipo=%d estrellas=%d chaleco=%d armour=%.0f", copType, lvl, give ? 1 : 0, *(float*)((char*)self + OFF_PED_ARMOUR));
        } else LOGI("cop creado tipo=%d pero FindPlayerWanted=null", copType);
    }
    armMap[self] = *(float*)((char*)self + OFF_PED_ARMOUR);
    return r;
}

// ---------- Hook 1b: ProcessControl de CCopPed (detecta que el chaleco llego a 0) ----------
static void (*CCopPed_PC)(void*) = nullptr;
static void CCopPed_PC_hook(void* self)
{
    CCopPed_PC(self);
    float cur = *(float*)((char*)self + OFF_PED_ARMOUR);
    auto it = armMap.find(self);
    if (it != armMap.end()) {
        if (it->second > 0.f && cur <= 0.f) PushBreak(self);
        it->second = cur;
    }
}

// ---------- Hook 2: dano contra la armadura -> detectar que se rompio ----------
static void (*AccountForPedArmour)(void* calc, void* ped, void* resp) = nullptr;
static void AccountForPedArmour_hook(void* calc, void* ped, void* resp)
{
    float before = *(float*)((char*)ped + OFF_PED_ARMOUR);
    AccountForPedArmour(calc, ped, resp);
    float after = *(float*)((char*)ped + OFF_PED_ARMOUR);
    if (before > 0.f && after <= 0.f && *(uintptr_t*)ped == copVtbl) {
        auto it = armMap.find(ped);
        if (it != armMap.end() && it->second > 0.f) { it->second = 0.f; PushBreak(ped); }
    }
}

// ---------- Dibujo del icono azul (chaleco) con rectangulos ----------
// rejilla 10 x 12
static const char* VEST[12] = {
    ".XX....XX.",
    ".XX....XX.",
    "XXXX..XXXX",
    "XXXXXXXXXX",
    ".XXXXXXXX.",
    ".XXXXXXXX.",
    ".XXXXXXXX.",
    ".XXXXXXXX.",
    ".XXXXXXXX.",
    ".XXXXXXXX.",
    ".XXXXXXXX.",
    ".XXXXXXXX.",
};
// grieta (celdas)
static const char* CRACK[12] = {
    "..........",
    "..........",
    "......C...",
    ".....C....",
    "......C...",
    ".....CC...",
    "....C.....",
    ".....C....",
    "....CC....",
    "...C......",
    "..........",
    "..........",
};

static void DrawIcon(float cx, float cy, float cell, float alpha)
{
    float x0 = cx - 5.f * cell, y0 = cy - 6.f * cell;
    uint8_t a = (uint8_t)(255.f * alpha);
    CRGBA dark = { 10, 25, 60, a }, blue = { 40, 120, 235, a }, hi = { 130, 190, 255, a }, crack = { 5, 10, 25, a };
    float pad = cell * 0.22f;
    for (int pass = 0; pass < 2; ++pass)
        for (int j = 0; j < 12; ++j)
            for (int i = 0; i < 10; ++i) {
                if (VEST[j][i] != 'X') continue;
                float l = x0 + i * cell, t = y0 + j * cell;
                CRect r;
                if (pass == 0) r = { l - pad, t + cell + pad, l + cell + pad, t - pad };
                else           r = { l, t + cell, l + cell, t };
                DrawRect(r, pass == 0 ? dark : ((i == 2 && j >= 3 && j <= 5) ? hi : blue));
            }
    for (int j = 0; j < 12; ++j)
        for (int i = 0; i < 10; ++i)
            if (CRACK[j][i] == 'C') {
                float l = x0 + i * cell, t = y0 + j * cell;
                CRect r = { l, t + cell, l + cell, t };
                DrawRect(r, crack);
            }
}

// ---------- Hook 3: CHud::Draw ----------
static void (*CHud_Draw)() = nullptr;
static void CHud_Draw_hook()
{
    CHud_Draw();
    if (!DrawRect) return;
    if (DEBUG_HUD) {
        // fila arriba al centro: verde=mod vivo | amarillos=estrellas leidas | rojos=polis con chaleco | blancos=polis creados | azules=chalecos rotos
        float x = 450.f, y = 10.f, c = 22.f;
        CRGBA green = {0,255,0,255}, yel = {255,220,0,255}, red = {255,40,40,255}, wht = {255,255,255,255}, blu = {60,140,255,255};
        CRect r = { x, y + c, x + c, y }; DrawRect(r, green); x += c * 2;
        int lv = 0;
        if (FindPlayerWanted) { void* w = FindPlayerWanted(-1); if (w) lv = *(int*)((char*)w + OFF_WANTED_LEVEL); }
        if (lv < 0 || lv > 6) lv = 7;
        for (int i = 0; i < lv; ++i) { CRect q = { x, y + c, x + c, y }; DrawRect(q, yel); x += c * 1.5f; }
        x += c; for (int i = 0; i < dbgArmored && i < 12; ++i) { CRect q = { x, y + c, x + c, y }; DrawRect(q, red); x += c * 1.5f; }
        x += c; for (int i = 0; i < dbgCtorCalls && i < 12; ++i) { CRect q = { x, y + c, x + c, y }; DrawRect(q, wht); x += c * 1.5f; }
        x += c; for (int i = 0; i < dbgBreaks && i < 12; ++i) { CRect q = { x, y + c, x + c, y }; DrawRect(q, blu); x += c * 1.5f; }
    }
    if (!CalcScreen) return;
    uint32_t now = *(volatile uint32_t*)(pGTASA + RVA_TIMER_MS);
    for (int k = 0; k < 8; ++k) {
        BreakEvt& e = evts[k];
        if (!e.active) continue;
        uint32_t dt = now - e.t0;
        if (dt > ICON_MS) { e.active = false; continue; }
        CVec3 out; float w = 0.f, h = 0.f;
        if (!CalcScreen(e.pos, &out, &w, &h, true, true)) continue;
        float prog = (float)dt / (float)ICON_MS;
        float cell = w * 0.07f; if (cell < 2.5f) cell = 2.5f; if (cell > 7.f) cell = 7.f;
        float alpha = prog < 0.7f ? 1.f : (1.f - prog) / 0.3f;
        DrawIcon(out.x, out.y - prog * cell * 6.f, cell, alpha);
    }
}

extern "C" void OnModLoad()
{
    srand((unsigned)time(nullptr));
    pGTASA = aml->GetLib("libGTASA.so");
    hGTASA = aml->GetLibHandle("libGTASA.so");
    if (!pGTASA || !hGTASA) { LOGI("libGTASA no encontrada"); return; }

    FindPlayerWanted = (FindPlayerWanted_t)Sym("_Z16FindPlayerWantedi");
    DrawRect         = (DrawRect_t)Sym("_ZN9CSprite2d8DrawRectERK5CRectRK5CRGBA");
    CalcScreen       = (CalcScreen_t)(pGTASA + RVA_CALCSCREEN);
    void* vt         = Sym("_ZTV7CCopPed");
    copVtbl          = vt ? (uintptr_t)vt + 16 : 0;

    void* sCtor = Sym("_ZN7CCopPedC2E8eCopType");
    void* sArm  = Sym("_ZN28CPedDamageResponseCalculator19AccountForPedArmourEP4CPedR18CPedDamageResponse");
    void* sHud  = Sym("_ZN4CHud4DrawEv");
    void* sPC   = Sym("_ZN7CCopPed14ProcessControlEv");
    LOGI("syms: ctor=%p armour=%p hud=%p vtbl=%p wanted=%p rect=%p", sCtor, sArm, sHud, vt, (void*)FindPlayerWanted, (void*)DrawRect);

    if (sCtor && FindPlayerWanted) aml->Hook(sCtor, (void*)CCopPed_ctor_hook, (void**)&CCopPed_ctor);
    if (sArm && copVtbl)           aml->Hook(sArm,  (void*)AccountForPedArmour_hook, (void**)&AccountForPedArmour);
    if (sPC)                       aml->Hook(sPC,   (void*)CCopPed_PC_hook, (void**)&CCopPed_PC);
    if (sHud && DrawRect)          aml->Hook(sHud,  (void*)CHud_Draw_hook, (void**)&CHud_Draw);
    LOGI("CopArmor cargado");
}
