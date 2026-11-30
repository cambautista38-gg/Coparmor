// CopArmor 64 - Chalecos antibalas para policias / SWAT / FBI / ejercito en GTA SA Android 2.10 (arm64) con AML.
// Direcciones/offsets sacados del libGTASA.so (arm64) v2.10.
#include <mod/amlmod.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <android/log.h>
#include <stdio.h>
#include <stdarg.h>
#include <unordered_map>

#define TAG "CopArmor"

MYMOD(net.copamor.gtasa, CopArmor, 1.0, user)

// ---------------- Ajustes (cambialos y recompila) ----------------
// Probabilidad de que un policia nuevo salga con chaleco, segun estrellas 0..6
static const float CHANCE[7] = { 0.00f, 0.25f, 0.50f, 0.75f, 1.00f, 1.00f, 1.00f };
// Armadura que recibe segun estrellas 0..6
static const float ARMOUR[7] = { 0.f, 50.f, 50.f, 100.f, 150.f, 200.f, 300.f };
// Tipos afectados: 0 ciudad, 1 moto, 2 sheriff, 3-4 SWAT, 5 FBI, 6 ejercito
static const int MAX_COP_TYPE = 6;
// Patrullas: policias extra y armas al azar (25 escopeta, 29 MP5, 31 M4)
static const int  CAR_EXTRA_PASSENGERS  = 2;   // carros de policia: conductor + 2 = 3 policias
static const int  BIKE_EXTRA_PASSENGERS = 1;   // motos de policia: conductor + 1 = 2 policias
static const int  COP_WEAPONS[3] = { 25, 29, 31 };
static const unsigned COP_AMMO = 1000;
// Armas de los policias a pie segun estrellas (4, 5 y 6). Solo policia normal, moto, sheriff y FBI.
// 22 pistola | 25 escopeta | 27 escopeta de combate | 28 micro SMG | 29 MP5 | 30 AK-47 | 31 M4 | 32 Tec-9
static const int STAR4_WEAPONS[4] = { 25, 29, 28, 32 };
static const int STAR5_WEAPONS[4] = { 30, 31, 27, 29 };
static const int STAR6_WEAPONS[4] = { 31, 30, 27, 30 };
static const unsigned HOLD_MS   = 2000;  // el chaleco entero sigue visible este tiempo despues del ultimo disparo
static const unsigned BROKEN_MS = 2200;  // el chaleco roto (con grieta) se queda este tiempo
static const float ICON_SIZE = 0.14f;    // ancho del icono (mas chico = numero menor)
static const float ICON_SIDE = 0.24f;    // cuanto se corre a la derecha de la barriga
// -----------------------------------------------------------------

// Offsets (arm64 v2.10)
static const int OFF_PED_ARMOUR   = 0x6b4;  // float CPed::m_fArmour
static const int OFF_PED_MATRIX   = 0x18;   // CMatrix* ; pos en matrix+0x30, si no hay matrix pos en +0x8
static const int OFF_WANTED_LEVEL = 0x2c;   // CWanted::m_nWantedLevel
static const uintptr_t RVA_CALCSCREEN = 0x6e9df8; // CSprite::CalcScreenCoors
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
static void* Sym(const char* n) { return (void*)aml->GetSym(hGTASA, n); }
static inline uint32_t NowMs() { return *(volatile uint32_t*)(pGTASA + RVA_TIMER_MS); }

static void Log(const char* fmt, ...)
{
    char buf[256]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    __android_log_print(ANDROID_LOG_INFO, TAG, "%s", buf);
}

// ---------- Iconos (cuadricula de color) ----------
static const int VGW = 14, VGH = 16;
static const uint32_t VEST_OK[16][14] = {
  {0,0,0xff23559f,0xff1b52a7,0xff0f2c75,0,0,0,0,0,0xff1e55a7,0xff255faf,0,0},
  {0,0,0xff2768bd,0xff2066c4,0xff134297,0xff0c3282,0,0,0xff0c327f,0xff0f3a8b,0xff1e62bf,0xff2065c1,0,0},
  {0,0,0xff2969bb,0xff1f75e0,0xff1757b5,0xff184ea5,0xff0f4197,0xff0f439a,0xff12469b,0xff1c5db9,0xff1a63c5,0xff246fca,0,0},
  {0,0,0xff2b6ec2,0xff1a5fbd,0xff1f74dd,0xff2479de,0xff2c7ad4,0xff2970c6,0xff2978d5,0xff2077e1,0xff1a5dbb,0xff226cca,0,0},
  {0,0,0xff2d71c5,0xff2573d2,0xff2977d4,0xff2a79d7,0xff2a79d6,0xff2776d5,0xff2575d5,0xff2474d5,0xff2374d5,0xff2979d6,0,0},
  {0,0,0xff2c71c5,0xff2574d7,0xff1f77e2,0xff1f77e2,0xff1f77e2,0xff1f77e2,0xff1f77e1,0xff1f77e2,0xff1f77e2,0xff2274d8,0,0},
  {0,0,0xff297cdd,0xff1d5ab0,0xff1c5bb2,0xff1a5db9,0xff1a63c5,0xff1a64c6,0xff1961c1,0xff1a62c2,0xff1a65c6,0xff1f6ed0,0xff2259a6,0},
  {0,0xff2459a5,0xff1f74de,0xff2474d6,0xff1f77e2,0xff1f77e2,0xff1f77e1,0xff1f77e2,0xff1f77e3,0xff1f77e2,0xff1f77e2,0xff206ccb,0xff1e5db3,0},
  {0,0xff2465ba,0xff1b5ebc,0xff1c68cc,0xff1a66c9,0xff1962c3,0xff1861c3,0xff1963c5,0xff1a65c8,0xff1a65c8,0xff1a66c8,0xff2065bc,0xff1c60b9,0xff2262b4},
  {0xff397ec9,0xff3878bc,0xff235399,0xff3a7dc3,0xff2a64ae,0xff1d6cd2,0xff1e73dc,0xff1e71d9,0xff1b63c4,0xff2b67b2,0xff3d82c8,0xff265ca6,0xff3273bb,0xff2d67af},
  {0xff1f5aad,0xff1a5ebd,0xff1e5cb2,0xff1e76e1,0xff1d5baf,0xff154999,0xff174fa2,0xff164d9b,0xff144896,0xff185ab8,0xff1e76e0,0xff1f5cb2,0xff1b66ca,0xff236ac5},
  {0xff1d4d99,0xff1857b4,0xff1a52a7,0xff206ed2,0xff195bb7,0xff123c8a,0xff154ba1,0xff144598,0xff103883,0xff1758b5,0xff206ccf,0xff1954ac,0xff1959b7,0xff184898},
  {0xff275ca4,0xff1f76e2,0xff154190,0xff1651ac,0xff144ea8,0xff13418e,0xff1956ac,0xff1953a6,0xff154795,0xff144ca6,0xff154da3,0xff174798,0xff144ba3,0xff17418b},
  {0,0xff154ca4,0xff143f8e,0xff1e6bcf,0xff1a62c6,0xff113d8d,0xff164ea7,0xff154ba0,0xff123e8c,0xff185dbe,0xff185fc2,0xff154292,0xff185bb9,0xff133b86},
  {0,0,0xff103b90,0xff1753ae,0xff1653ae,0xff1c6cd4,0xff1f75e0,0xff1f75e2,0xff1d6fd9,0xff144da5,0xff1651ab,0xff1556b5,0xff0d2d79,0},
  {0,0,0,0xff0d3384,0xff0f3a8d,0xff104095,0xff12469d,0xff1449a0,0xff13469a,0xff113f93,0xff0d3688,0xff0c2f7e,0,0},
};
static const uint32_t VEST_BREAK[16][14] = {
  {0,0,0xff2457a1,0xff1d53a8,0xff0f2d76,0,0,0,0,0,0xff1f56a9,0xff2660b1,0,0},
  {0,0,0xff296bbf,0xff2167c6,0xff144299,0xff0c3384,0,0,0xff0c317f,0xff103a8c,0xff1f64c3,0xff2167c5,0,0},
  {0,0,0xff2a6abd,0xff2077e4,0xff1958b7,0xff184fa7,0xff104299,0xff10449d,0xff12469d,0xff1d5ebc,0xff1a66ca,0xff2886d9,0,0},
  {0,0,0xff2c6fc5,0xff1b60c0,0xff2075e2,0xff267ae3,0xff2d7cd8,0xff2971ca,0xff2b7ad9,0xff2079e5,0xff1b6fc8,0xff2ba4ee,0xff84b4cb,0xff7ed2e4},
  {0,0,0xff2e73c7,0xff2775d6,0xff2b79d8,0xff2b7bdb,0xff2c7bda,0xff2879da,0xff267adb,0xff2588e3,0xff2faceb,0xff34b5ed,0xff96c6db,0xff9fdbe9},
  {0,0,0xff2d73c8,0xff2676da,0xff2179e7,0xff2179e7,0xff1f7cea,0xff219af5,0xff2cb3f8,0xff4dd9f7,0xff3ecff6,0xff33b3e3,0xff7ac8dc,0xff97c7da},
  {0,0,0xff2a7ee0,0xff1e5bb2,0xff1d5db6,0xff1a64c1,0xff1d8cdf,0xff4ccef4,0xff30a8ea,0xff2297df,0xff1d8cda,0xff217fdc,0xff2366b0,0},
  {0,0xff265ca7,0xff1e79e4,0xff247edf,0xff2091f2,0xff31b8f8,0xff4adcf8,0xff40d8f7,0xff1f92f5,0xff1d81ec,0xff1d80ea,0xff2174d3,0xff2062b7,0},
  {0,0xff256bbf,0xff2697d3,0xff35bef2,0xff2fbaf1,0xff47dbf8,0xff23b2f9,0xff2dbef9,0xff40cff7,0xff2cb4ee,0xff2ba0e5,0xff34a5e2,0xff2ca4e7,0xff287cc5},
  {0xff3b80cb,0xff3a80c5,0xff2876b4,0xff3c8ed2,0xff2c77c1,0xff2da8e6,0xff1d82ea,0xff22a2f1,0xff4abfe3,0xff2d7ec4,0xff3f87ce,0xff2761aa,0xff3580c7,0xff3072b9},
  {0xff205baf,0xff1a5fc0,0xff1f5fb6,0xff2078e6,0xff2478cb,0xff1e77c1,0xff1855a7,0xff2888c5,0xff2987c4,0xff185cbd,0xff2077e5,0xff205db5,0xff1c67cf,0xff246bc7},
  {0xff4877b2,0xff1858b6,0xff1a53aa,0xff2170d7,0xff1a62c0,0xff12408c,0xff154ea4,0xff1e73bd,0xff2873af,0xff185bbb,0xff216ed3,0xff1955b0,0xff1a5aba,0xff184999},
  {0xff74a6d0,0xff2078e6,0xff154293,0xff1752ae,0xff144fac,0xff134290,0xff1a5aaf,0xff1f74c3,0xff2174b1,0xff144daa,0xff164ea7,0xff17489a,0xff154ca6,0xff18428c},
  {0,0xff144da6,0xff144090,0xff1f6dd3,0xff1b63c8,0xff113d8e,0xff1650aa,0xff185fb1,0xff1d72b4,0xff1860c4,0xff1861c5,0xff154393,0xff185bbb,0xff123a86},
  {0,0,0xff0f3c90,0xff1753b0,0xff1653b1,0xff1d6dd8,0xff1f77e5,0xff2295f4,0xff209af1,0xff1351ab,0xff1552ae,0xff1556b8,0xff0c2d79,0},
  {0,0,0,0xff0c3386,0xff0f3a8e,0xff0f4097,0xff12469f,0xff1557ac,0xff1352a6,0xff103f95,0xff0c3689,0xff0b2f7f,0,0},
};

static void DrawGrid(const uint32_t (*px)[VGW], float cx, float cy, float width, float alpha)
{
    float cell = width / (float)VGW;
    float x0 = cx - width * 0.5f, y0 = cy - cell * VGH * 0.5f;
    for (int j = 0; j < VGH; ++j)
        for (int i = 0; i < VGW; ++i) {
            uint32_t c = px[j][i];
            if (!c) continue;
            CRGBA col = { (uint8_t)((c >> 16) & 255), (uint8_t)((c >> 8) & 255), (uint8_t)(c & 255), (uint8_t)(255.f * alpha) };
            float l = x0 + i * cell, t = y0 + j * cell;
            CRect r = { l, t + cell + 0.4f, l + cell + 0.4f, t };
            DrawRect(r, col);
        }
}

// ---------- Seguimiento de cada policia ----------
struct Tracked {
    float x, y, z;       // ultima posicion de la barriga (mundo)
    float prev;          // armadura en el cuadro anterior
    uint32_t lastHit;    // ultima vez que perdio armadura (0 = nunca)
    uint32_t brokenAt;   // cuando se le rompio (0 = no roto)
};
static std::unordered_map<void*, Tracked> cops;
static void* activeCops[8];                 // solo los policias que muestran icono (maximo 8)
static int   activeN = 0;
static void MarkActive(void* p)
{
    for (int i = 0; i < activeN; ++i) if (activeCops[i] == p) return;
    if (activeN < 8) activeCops[activeN++] = p;
}

static void GiveCopStarWeapon(void* ped, int lvl, int type);

// ---------- Hook 1: constructor de CCopPed ----------
static void* (*CCopPed_ctor)(void* self, int copType) = nullptr;
static void* CCopPed_ctor_hook(void* self, int copType)
{
    void* r = CCopPed_ctor(self, copType);
    if (cops.size() > 400) { cops.clear(); activeN = 0; }
    if (copType >= 0 && copType <= MAX_COP_TYPE && FindPlayerWanted) {
        void* w = FindPlayerWanted(-1);
        if (w) {
            int lvl = *(int*)((char*)w + OFF_WANTED_LEVEL);
            if (lvl < 0) lvl = 0; if (lvl > 6) lvl = 6;
            if (CHANCE[lvl] > 0.f && (rand() % 1000) < (int)(CHANCE[lvl] * 1000.f))
                *(float*)((char*)self + OFF_PED_ARMOUR) = ARMOUR[lvl];
            GiveCopStarWeapon(self, lvl, copType);
        }
    }
    Tracked t = { 0, 0, 0, *(float*)((char*)self + OFF_PED_ARMOUR), 0, 0 };
    cops[self] = t;
    return r;
}

// ---------- Hook 2: ProcessControl de CCopPed (cada cuadro, cada policia vivo) ----------
static void (*CCopPed_PC)(void*) = nullptr;
static void CCopPed_PC_hook(void* self)
{
    CCopPed_PC(self);
    float cur = *(float*)((char*)self + OFF_PED_ARMOUR);
    auto it = cops.find(self);
    if (it == cops.end()) { Tracked t = { 0, 0, 0, cur, 0, 0 }; it = cops.emplace(self, t).first; }
    Tracked& t = it->second;
    char* m = *(char**)((char*)self + OFF_PED_MATRIX);
    const float* p = m ? (const float*)(m + 0x30) : (const float*)((char*)self + 0x8);
    t.x = p[0]; t.y = p[1]; t.z = p[2] + 0.1f;
    if (t.prev > 0.f && cur < t.prev - 0.01f) {        // recibio dano en el chaleco
        t.lastHit = NowMs();
        MarkActive(self);
        if (cur <= 0.f && t.brokenAt == 0) { t.brokenAt = t.lastHit; }
    }
    if (cur > 0.f) t.brokenAt = 0;                      // si le vuelven a dar armadura
    t.prev = cur;
}

// ---------- Hook 4: ocupantes de las patrullas ----------
typedef void* (*SetupPassenger_t)(void*, int, int, bool, bool);
typedef int   (*GiveWeapon_t)(void*, int, unsigned, bool);
typedef void  (*SetCurrentWeapon_t)(void*, int);
typedef void* (*FindPlayerPed_t)(int);
typedef void  (*ClearTasks_t)(void*, bool, bool);
typedef void* (*TaskNew_t)(unsigned long);
typedef void  (*CopInCarCtor_t)(void*, void*, void*, void*, bool);
typedef void  (*SetTask_t)(void*, void*, int, bool);
static SetupPassenger_t   SetupPassenger = nullptr;
static GiveWeapon_t       GiveWeaponF = nullptr;
static SetCurrentWeapon_t SetCurrentWeaponF = nullptr;
static FindPlayerPed_t    FindPlayerPedF = nullptr;
static ClearTasks_t       ClearTasksF = nullptr;
static TaskNew_t          TaskNewF = nullptr;
static CopInCarCtor_t     CopInCarCtor = nullptr;
static SetTask_t          SetTaskF = nullptr;
static const int OFF_VEH_DRIVER = 0x5a0, OFF_VEH_PASSENGERS = 0x5a8, OFF_PED_INTEL = 0x538;

// Da el arma al instante y la deja en la mano, asi aparecen ya armados
static void EquipWeapon(void* ped, int weapon)
{
    if (!ped || !GiveWeaponF) return;
    GiveWeaponF(ped, weapon, COP_AMMO, true);
    if (SetCurrentWeaponF) SetCurrentWeaponF(ped, weapon);
}

static void GiveCopStarWeapon(void* ped, int lvl, int type)
{
    if (lvl < 4 || !GiveWeaponF) return;
    if (!(type == 0 || type == 1 || type == 2 || type == 5)) return;
    const int* list = lvl == 4 ? STAR4_WEAPONS : (lvl == 5 ? STAR5_WEAPONS : STAR6_WEAPONS);
    EquipWeapon(ped, list[rand() % 4]);
}

static void GiveRandomCopWeapon(void* ped)
{
    EquipWeapon(ped, COP_WEAPONS[rand() % 3]);
}

static void (*CarAI_AddPoliceCarOccupants)(void*, bool) = nullptr;
static void CarAI_AddPoliceCarOccupants_hook(void* veh, bool b)
{
    CarAI_AddPoliceCarOccupants(veh, b);
    int model = *(uint16_t*)((char*)veh + 0x32);
    bool car = (model >= 596 && model <= 599), bike = (model == 523);
    if (!car && !bike) return;
    if (!SetupPassenger) return;
    int extra = car ? CAR_EXTRA_PASSENGERS : BIKE_EXTRA_PASSENGERS;
    void* driver = *(void**)((char*)veh + OFF_VEH_DRIVER);
    for (int i = 0; i < extra; ++i) {
        bool had = *(void**)((char*)veh + OFF_VEH_PASSENGERS + i * 8) != nullptr;
        void* ped = SetupPassenger(veh, i, -1, false, false);
        if (ped && !had && driver && ClearTasksF && TaskNewF && CopInCarCtor && SetTaskF && FindPlayerPedF) {
            // mismo comportamiento que el pasajero normal de la patrulla
            ClearTasksF(*(void**)((char*)ped + OFF_PED_INTEL), true, true);
            void* intel = *(void**)((char*)ped + OFF_PED_INTEL);
            void* task = TaskNewF(0x50);
            CopInCarCtor(task, veh, driver, FindPlayerPedF(-1), false);
            SetTaskF((char*)intel + 8, task, 3, true);
        }
    }
    GiveRandomCopWeapon(*(void**)((char*)veh + OFF_VEH_DRIVER));
    for (int i = 0; i < 3; ++i) GiveRandomCopWeapon(*(void**)((char*)veh + OFF_VEH_PASSENGERS + i * 8));
}

// ---------- Hook 3: CHud::Draw ----------
static void (*CHud_Draw)() = nullptr;
static void CHud_Draw_hook()
{
    CHud_Draw();
    if (activeN == 0 || !DrawRect || !CalcScreen) return;
    uint32_t now = NowMs();
    for (int k = 0; k < activeN; ) {
        auto it = cops.find(activeCops[k]);
        bool drop = it == cops.end();
        if (!drop) {
            Tracked& t = it->second;
            bool broken = t.brokenAt != 0;
            drop = broken ? (now - t.brokenAt > BROKEN_MS) : (now - t.lastHit > HOLD_MS);
            if (!drop) {
                CVec3 wp = { t.x, t.y, t.z }, up = { t.x, t.y, t.z + 1.0f }, o0, o1; float w = 0.f, h = 0.f;
                if (CalcScreen(wp, &o0, &w, &h, true, true) && CalcScreen(up, &o1, &w, &h, true, true)) {
                    float ppu = o0.y - o1.y; if (ppu < 0.f) ppu = -ppu;     // pixeles por unidad de mundo
                    float width = ppu * ICON_SIZE; if (width < 5.f) width = 5.f; if (width > 28.f) width = 28.f;
                    float alpha = 1.f;
                    if (broken) { float pr = (float)(now - t.brokenAt) / (float)BROKEN_MS; if (pr > 0.7f) alpha = (1.f - pr) / 0.3f; }
                    DrawGrid(broken ? VEST_BREAK : VEST_OK, o0.x + ppu * ICON_SIDE, o0.y, width, alpha);
                }
            }
        }
        if (drop) activeCops[k] = activeCops[--activeN]; else ++k;
    }
}

extern "C" void OnModLoad()
{
    srand((unsigned)time(nullptr));
    pGTASA = aml->GetLib("libGTASA.so");
    hGTASA = aml->GetLibHandle("libGTASA.so");
    if (!pGTASA || !hGTASA) { Log("libGTASA no encontrada"); return; }

    FindPlayerWanted = (FindPlayerWanted_t)Sym("_Z16FindPlayerWantedi");
    DrawRect         = (DrawRect_t)Sym("_ZN9CSprite2d8DrawRectERK5CRectRK5CRGBA");
    CalcScreen       = (CalcScreen_t)(pGTASA + RVA_CALCSCREEN);

    void* sCtor = Sym("_ZN7CCopPedC2E8eCopType");
    void* sPC   = Sym("_ZN7CCopPed14ProcessControlEv");
    void* sHud  = Sym("_ZN4CHud4DrawEv");
    void* sOcc  = Sym("_ZN6CCarAI21AddPoliceCarOccupantsEP8CVehicleb");
    SetupPassenger    = (SetupPassenger_t)Sym("_ZN8CVehicle14SetupPassengerEiibb");
    GiveWeaponF       = (GiveWeapon_t)Sym("_ZN4CPed10GiveWeaponE11eWeaponTypejb");
    SetCurrentWeaponF = (SetCurrentWeapon_t)Sym("_ZN4CPed16SetCurrentWeaponE11eWeaponType");
    FindPlayerPedF    = (FindPlayerPed_t)Sym("_Z13FindPlayerPedi");
    ClearTasksF       = (ClearTasks_t)Sym("_ZN16CPedIntelligence10ClearTasksEbb");
    TaskNewF          = (TaskNew_t)Sym("_ZN5CTasknwEm");
    CopInCarCtor      = (CopInCarCtor_t)Sym("_ZN20CTaskComplexCopInCarC1EP8CVehicleP4CPedS3_b");
    SetTaskF          = (SetTask_t)Sym("_ZN12CTaskManager7SetTaskEP5CTaskib");
    Log("syms: ctor=%p pc=%p hud=%p wanted=%p rect=%p", sCtor, sPC, sHud, (void*)FindPlayerWanted, (void*)DrawRect);

    if (sCtor && FindPlayerWanted) aml->Hook(sCtor, (void*)CCopPed_ctor_hook, (void**)&CCopPed_ctor);
    if (sPC)                       aml->Hook(sPC,   (void*)CCopPed_PC_hook, (void**)&CCopPed_PC);
    if (sOcc && SetupPassenger)    aml->Hook(sOcc,  (void*)CarAI_AddPoliceCarOccupants_hook, (void**)&CarAI_AddPoliceCarOccupants);
    if (sHud && DrawRect)          aml->Hook(sHud,  (void*)CHud_Draw_hook, (void**)&CHud_Draw);
    Log("CopArmor cargado");
}
