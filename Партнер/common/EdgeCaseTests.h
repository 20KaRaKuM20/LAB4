// EdgeCaseTests.h - спільний набір тестів граничних і некоректних даних
// для PolySolverDLL. НЕ підключає PolySolverCAPI.h: працює через структуру
// вказівників на функції, тому використовується в обох проєктах:
//   Project1 (неявне)  - заповнює PolyApi адресами імпортованих функцій;
//   Project2 (явне)    - заповнює PolyApi результатами GetProcAddress().
//
// Кожен тест виконується в окремому потоці під захистом SEH (__try/__except),
// тому навіть Access Violation усередині DLL не зупиняє програму, а фіксується
// у звіті. Якщо функція не повертає керування за kTimeoutMs - вердикт HANG.

#pragma once
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <limits>
#include <vector>

struct PolyApi
{
    double (*evaluate)(const double*, size_t, double);
    double (*derivative)(const double*, size_t, double);
    int    (*newton_root)(const double*, size_t, double, double, int, double*);
    int    (*find_roots)(const double*, size_t, double, double, double, double, int,
                         double*, size_t, size_t*);
};

namespace edge {

constexpr DWORD  kTimeoutMs = 5000;
const double kNaN = std::numeric_limits<double>::quiet_NaN();
const double kInf = std::numeric_limits<double>::infinity();

struct Ctx
{
    const PolyApi* api;
    char  actual[160];
    bool  pass;
    void (*body)(Ctx&);
};

inline bool isNaN(double v) { return std::isnan(v); }

// --- SEH-обгортка: без об'єктів з деструкторами всередині (вимога __try) ---
inline int GuardedCall(Ctx* c, DWORD* code)
{
    __try { c->body(*c); return 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { *code = GetExceptionCode(); return 1; }
}

struct ThreadArgs { Ctx* c; DWORD code; int crashed; };

inline DWORD WINAPI ThreadProc(LPVOID p)
{
    ThreadArgs* a = static_cast<ThreadArgs*>(p);
    a->crashed = GuardedCall(a->c, &a->code);
    return 0;
}

struct Stats { int ok = 0, mismatch = 0, crash = 0, hang = 0; };

// Фільтр груп тестів (E, D, N, F); nullptr - усі групи
inline const char*& Filter() { static const char* f = nullptr; return f; }
inline bool Sel(char g) { return Filter() == nullptr || std::strchr(Filter(), g) != nullptr; }

inline void Run(const PolyApi& api, Stats& st, const char* id, const char* name,
                const char* expected, void (*body)(Ctx&))
{
    if (!Sel(id[0])) return;
    Ctx c{};
    c.api = &api; c.body = body; c.pass = false;
    std::snprintf(c.actual, sizeof(c.actual), "-");

    ThreadArgs a{ &c, 0, 0 };
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);

    HANDLE h = CreateThread(nullptr, 0, ThreadProc, &a, 0, nullptr);
    DWORD w = WaitForSingleObject(h, kTimeoutMs);
    QueryPerformanceCounter(&t1);
    double ms = 1000.0 * double(t1.QuadPart - t0.QuadPart) / double(f.QuadPart);

    const char* verdict;
    char info[200];
    if (w == WAIT_TIMEOUT)
    {
        TerminateThread(h, 1);                       // примусово зупиняємо завислий тест
        verdict = "HANG";
        std::snprintf(info, sizeof(info), "не повернула керування за %lu мс", kTimeoutMs);
        ++st.hang;
    }
    else if (a.crashed)
    {
        verdict = "CRASH";
        std::snprintf(info, sizeof(info), "виняток 0x%08lX%s", a.code,
                      a.code == 0xC0000005 ? " (Access Violation)" : "");
        ++st.crash;
    }
    else
    {
        verdict = c.pass ? "OK" : "MISMATCH";
        std::snprintf(info, sizeof(info), "%s", c.actual);
        c.pass ? ++st.ok : ++st.mismatch;
    }
    CloseHandle(h);

    std::printf("[%-3s] %-8s %s\n", id, verdict, name);
    std::printf("        очікування: %s\n", expected);
    std::printf("        фактично  : %s  (%.1f мс)\n", info, ms);
}

// ------------------------------- тестові дані -------------------------------
static const double kCubic[]  = { -6.0, 11.0, -6.0, 1.0 };   // (x-1)(x-2)(x-3)
static const double kNoReal[] = { 1.0, 0.0, 1.0 };           // x^2 + 1
static const double kSquare[] = { 1.0, -2.0, 1.0 };          // (x-1)^2, кратний корінь
static const double kParab[]  = { -4.0, 0.0, 1.0 };          // x^2 - 4, P'(0) = 0

#define EVAL(c, ...)  (c).api->evaluate(__VA_ARGS__)
#define DERIV(c, ...) (c).api->derivative(__VA_ARGS__)
#define NEWT(c, ...)  (c).api->newton_root(__VA_ARGS__)
#define FIND(c, ...)  (c).api->find_roots(__VA_ARGS__)

inline void SetD(Ctx& c, double v, bool pass)
{ std::snprintf(c.actual, sizeof(c.actual), "%.10g", v); c.pass = pass; }

inline void SetRc(Ctx& c, int rc, double root, bool pass)
{ std::snprintf(c.actual, sizeof(c.actual), "код %d, root = %.10g", rc, root); c.pass = pass; }

inline void SetFind(Ctx& c, int rc, size_t cnt, const double* r, bool pass)
{
    int k = std::snprintf(c.actual, sizeof(c.actual), "код %d, count = %zu", rc, cnt);
    for (size_t i = 0; i < cnt && i < 4 && k < 120; ++i)
        k += std::snprintf(c.actual + k, sizeof(c.actual) - k, "%s%.6g", i ? ", " : " [", r[i]);
    if (cnt) std::snprintf(c.actual + k, sizeof(c.actual) - k, "]");
    c.pass = pass;
}

inline Stats RunAll(const PolyApi& api)
{
    Stats st;
    std::printf("\n========== ТЕСТИ ГРАНИЧНИХ ТА НЕКОРЕКТНИХ ДАНИХ ==========\n");
    std::printf("(кожен тест - в окремому потоці під SEH, таймаут %lu мс)\n", kTimeoutMs);

    // ---------------- poly_evaluate ----------------
    if (Sel('E')) std::printf("\n--- poly_evaluate ---\n");
    Run(api, st, "E1", "coeffs = nullptr, n = 3", "NaN, без збою", [](Ctx& c) {
        double v = EVAL(c, nullptr, 3, 1.0); SetD(c, v, isNaN(v)); });
    Run(api, st, "E2", "n = 0 (порожній масив)", "NaN", [](Ctx& c) {
        double v = EVAL(c, kCubic, 0, 1.0); SetD(c, v, isNaN(v)); });
    Run(api, st, "E3", "x = NaN", "NaN", [](Ctx& c) {
        double v = EVAL(c, kCubic, 4, kNaN); SetD(c, v, isNaN(v)); });
    Run(api, st, "E4", "x = +Inf", "NaN", [](Ctx& c) {
        double v = EVAL(c, kCubic, 4, kInf); SetD(c, v, isNaN(v)); });
    Run(api, st, "E5", "коефіцієнт = +Inf", "NaN", [](Ctx& c) {
        const double k[] = { 1.0, kInf, 1.0 };
        double v = EVAL(c, k, 3, 1.0); SetD(c, v, isNaN(v)); });
    Run(api, st, "E6", "n = 1 (константа 7), x = 123", "7", [](Ctx& c) {
        const double k[] = { 7.0 };
        double v = EVAL(c, k, 1, 123.0); SetD(c, v, v == 7.0); });
    Run(api, st, "E7", "переповнення: x^2 при x = 1e200", "+Inf, без збою", [](Ctx& c) {
        const double k[] = { 0.0, 0.0, 1.0 };
        double v = EVAL(c, k, 3, 1e200); SetD(c, v, std::isinf(v)); });
    Run(api, st, "E8", "надвеликий масив: 10 000 000 коефіцієнтів (= 1), x = 0.5", "~2.0", [](Ctx& c) {
        static std::vector<double> big(10'000'000, 1.0);
        double v = EVAL(c, big.data(), big.size(), 0.5); SetD(c, v, std::fabs(v - 2.0) < 1e-9); });
    Run(api, st, "E9", "n більше реального розміру (3 ел., n = 10^12) - порушення контракту клієнтом",
        "не перевіряється бібліотекою (UB)", [](Ctx& c) {
        double* k = new double[3]{ 1.0, 2.0, 3.0 };
        double v = EVAL(c, k, 1'000'000'000'000ull, 1.0); delete[] k;
        std::snprintf(c.actual, sizeof(c.actual), "%.10g (випадково без збою)", v); c.pass = true; });

    // ---------------- poly_derivative ----------------
    if (Sel('D')) std::printf("\n--- poly_derivative ---\n");
    Run(api, st, "D1", "coeffs = nullptr", "NaN", [](Ctx& c) {
        double v = DERIV(c, nullptr, 4, 1.0); SetD(c, v, isNaN(v)); });
    Run(api, st, "D2", "n = 0", "NaN", [](Ctx& c) {
        double v = DERIV(c, kCubic, 0, 1.0); SetD(c, v, isNaN(v)); });
    Run(api, st, "D3", "x = -Inf", "NaN", [](Ctx& c) {
        double v = DERIV(c, kCubic, 4, -kInf); SetD(c, v, isNaN(v)); });
    Run(api, st, "D4", "n = 1 (константа) -> похідна", "0", [](Ctx& c) {
        const double k[] = { 5.0 };
        double v = DERIV(c, k, 1, 3.0); SetD(c, v, v == 0.0); });
    Run(api, st, "D5", "контроль: P'(2) для (x-1)(x-2)(x-3)", "-1", [](Ctx& c) {
        double v = DERIV(c, kCubic, 4, 2.0); SetD(c, v, std::fabs(v + 1.0) < 1e-12); });

    // ---------------- poly_newton_root ----------------
    if (Sel('N')) std::printf("\n--- poly_newton_root ---\n");
    Run(api, st, "N1", "out_root = nullptr", "-1, без збою", [](Ctx& c) {
        int rc = NEWT(c, kCubic, 4, 3.7, 1e-10, 100, nullptr); SetRc(c, rc, kNaN, rc == -1); });
    Run(api, st, "N2", "coeffs = nullptr", "-1, root = NaN", [](Ctx& c) {
        double r = 0; int rc = NEWT(c, nullptr, 4, 1.0, 1e-10, 100, &r); SetRc(c, rc, r, rc == -1 && isNaN(r)); });
    Run(api, st, "N3", "tol = 0", "-1", [](Ctx& c) {
        double r = 0; int rc = NEWT(c, kCubic, 4, 3.7, 0.0, 100, &r); SetRc(c, rc, r, rc == -1); });
    Run(api, st, "N4", "tol < 0", "-1", [](Ctx& c) {
        double r = 0; int rc = NEWT(c, kCubic, 4, 3.7, -1e-6, 100, &r); SetRc(c, rc, r, rc == -1); });
    Run(api, st, "N5", "tol = NaN", "-1", [](Ctx& c) {
        double r = 0; int rc = NEWT(c, kCubic, 4, 3.7, kNaN, 100, &r); SetRc(c, rc, r, rc == -1); });
    Run(api, st, "N6", "max_iter = 0", "-1", [](Ctx& c) {
        double r = 0; int rc = NEWT(c, kCubic, 4, 3.7, 1e-10, 0, &r); SetRc(c, rc, r, rc == -1); });
    Run(api, st, "N7", "max_iter < 0", "-1", [](Ctx& c) {
        double r = 0; int rc = NEWT(c, kCubic, 4, 3.7, 1e-10, -5, &r); SetRc(c, rc, r, rc == -1); });
    Run(api, st, "N8", "x0 = +Inf", "-1", [](Ctx& c) {
        double r = 0; int rc = NEWT(c, kCubic, 4, kInf, 1e-10, 100, &r); SetRc(c, rc, r, rc == -1); });
    Run(api, st, "N9", "x^2 + 1 (немає дійсних коренів)", "-2 (не зійшовся)", [](Ctx& c) {
        double r = 0; int rc = NEWT(c, kNoReal, 3, 0.5, 1e-10, 100, &r); SetRc(c, rc, r, rc == -2); });
    Run(api, st, "N10", "x^2 - 4 з x0 = 0 (P'(x0) = 0)", "-2 (ділення на 0 відловлено)", [](Ctx& c) {
        double r = 0; int rc = NEWT(c, kParab, 3, 0.0, 1e-10, 100, &r); SetRc(c, rc, r, rc == -2); });
    Run(api, st, "N11", "константа 5 (коренів немає)", "-2", [](Ctx& c) {
        const double k[] = { 5.0 };
        double r = 0; int rc = NEWT(c, k, 1, 1.0, 1e-10, 100, &r); SetRc(c, rc, r, rc == -2); });
    Run(api, st, "N12", "нульовий поліном (константа 0)", "0, root = x0", [](Ctx& c) {
        const double k[] = { 0.0 };
        double r = 0; int rc = NEWT(c, k, 1, 1.5, 1e-10, 100, &r); SetRc(c, rc, r, rc == 0 && r == 1.5); });
    Run(api, st, "N13", "кратний корінь (x-1)^2, x0 = 3", "0, root ~ 1", [](Ctx& c) {
        double r = 0; int rc = NEWT(c, kSquare, 3, 3.0, 1e-10, 100, &r); SetRc(c, rc, r, rc == 0 && std::fabs(r - 1) < 1e-4); });
    Run(api, st, "N14", "max_iter = 1 (замало ітерацій)", "-2", [](Ctx& c) {
        double r = 0; int rc = NEWT(c, kCubic, 4, 3.7, 1e-10, 1, &r); SetRc(c, rc, r, rc == -2); });
    Run(api, st, "N15", "переповнення: 1e300*x^3 з x0 = 1e10", "-2 (Inf відловлено)", [](Ctx& c) {
        const double k[] = { 0.0, 0.0, 0.0, 1e300 };
        double r = 0; int rc = NEWT(c, k, 4, 1e10, 1e-10, 100, &r); SetRc(c, rc, r, rc == -2); });

    // ---------------- poly_find_roots ----------------
    if (Sel('F')) std::printf("\n--- poly_find_roots ---\n");
    Run(api, st, "F1", "out_roots = nullptr", "-1", [](Ctx& c) {
        size_t n = 99; int rc = FIND(c, kCubic, 4, -10, 10, 0.1, 1e-10, 100, nullptr, 10, &n);
        SetFind(c, rc, n, nullptr, rc == -1 && n == 0); });
    Run(api, st, "F2", "out_count = nullptr", "-1, без збою", [](Ctx& c) {
        double r[10]; int rc = FIND(c, kCubic, 4, -10, 10, 0.1, 1e-10, 100, r, 10, nullptr);
        SetFind(c, rc, 0, r, rc == -1); });
    Run(api, st, "F3", "coeffs = nullptr", "-1, count = 0", [](Ctx& c) {
        double r[10]; size_t n = 99; int rc = FIND(c, nullptr, 4, -10, 10, 0.1, 1e-10, 100, r, 10, &n);
        SetFind(c, rc, n, r, rc == -1 && n == 0); });
    Run(api, st, "F4", "step = 0 (нескінченний цикл?)", "-1", [](Ctx& c) {
        double r[10]; size_t n = 0; int rc = FIND(c, kCubic, 4, -10, 10, 0.0, 1e-10, 100, r, 10, &n);
        SetFind(c, rc, n, r, rc == -1); });
    Run(api, st, "F5", "step < 0", "-1", [](Ctx& c) {
        double r[10]; size_t n = 0; int rc = FIND(c, kCubic, 4, -10, 10, -0.1, 1e-10, 100, r, 10, &n);
        SetFind(c, rc, n, r, rc == -1); });
    Run(api, st, "F6", "x_min > x_max", "-1", [](Ctx& c) {
        double r[10]; size_t n = 0; int rc = FIND(c, kCubic, 4, 10, -10, 0.1, 1e-10, 100, r, 10, &n);
        SetFind(c, rc, n, r, rc == -1); });
    Run(api, st, "F7", "x_min = NaN", "-1", [](Ctx& c) {
        double r[10]; size_t n = 0; int rc = FIND(c, kCubic, 4, kNaN, 10, 0.1, 1e-10, 100, r, 10, &n);
        SetFind(c, rc, n, r, rc == -1); });
    Run(api, st, "F8", "x_max = +Inf", "-1", [](Ctx& c) {
        double r[10]; size_t n = 0; int rc = FIND(c, kCubic, 4, -10, kInf, 0.1, 1e-10, 100, r, 10, &n);
        SetFind(c, rc, n, r, rc == -1); });
    Run(api, st, "F9", "out_cap = 0", "-2, count = 0", [](Ctx& c) {
        double r[1]; size_t n = 99; int rc = FIND(c, kCubic, 4, -10, 10, 0.1, 1e-10, 100, r, 0, &n);
        SetFind(c, rc, n, r, rc == -2 && n == 0); });
    Run(api, st, "F10", "out_cap = 2, а коренів 3", "-2, count = 2, без виходу за буфер", [](Ctx& c) {
        double r[3] = { 0, 0, -777 }; size_t n = 0;
        int rc = FIND(c, kCubic, 4, -10, 10, 0.1, 1e-10, 100, r, 2, &n);
        SetFind(c, rc, n, r, rc == -2 && n == 2 && r[2] == -777); });
    Run(api, st, "F11", "x^2 + 1 (немає коренів)", "0, count = 0", [](Ctx& c) {
        double r[10]; size_t n = 99; int rc = FIND(c, kNoReal, 3, -10, 10, 0.1, 1e-10, 100, r, 10, &n);
        SetFind(c, rc, n, r, rc == 0 && n == 0); });
    Run(api, st, "F12", "кратний корінь (x-1)^2 - дублікати?", "0, count = 1", [](Ctx& c) {
        double r[10]; size_t n = 0; int rc = FIND(c, kSquare, 3, -10, 10, 0.1, 1e-10, 100, r, 10, &n);
        SetFind(c, rc, n, r, rc == 0 && n == 1); });
    Run(api, st, "F13", "x_min = x_max = 2 (вироджений інтервал)", "0, count = 1 [2]", [](Ctx& c) {
        double r[10]; size_t n = 0; int rc = FIND(c, kCubic, 4, 2, 2, 0.1, 1e-10, 100, r, 10, &n);
        SetFind(c, rc, n, r, rc == 0 && n == 1); });
    Run(api, st, "F14", "великий обсяг: [-1000; 1000], step = 0.001 (2 млн стартів)", "0, count = 3", [](Ctx& c) {
        double r[10]; size_t n = 0; int rc = FIND(c, kCubic, 4, -1000, 1000, 0.001, 1e-10, 100, r, 10, &n);
        SetFind(c, rc, n, r, rc == 0 && n == 3); });
    Run(api, st, "F15", "x_min = 1e17, x_max = 1e17 + 1000, step = 1 (step < ulp(x))",
        "-1 або 0 за скінченний час", [](Ctx& c) {
        double r[10]; size_t n = 0; int rc = FIND(c, kCubic, 4, 1e17, 1e17 + 1000, 1.0, 1e-10, 100, r, 10, &n);
        SetFind(c, rc, n, r, true); });

    std::printf("\n========== ПІДСУМОК ==========\n");
    std::printf("OK: %d | MISMATCH: %d | CRASH (перехоплено SEH): %d | HANG: %d | усього: %d\n",
                st.ok, st.mismatch, st.crash, st.hang, st.ok + st.mismatch + st.crash + st.hang);
    return st;
}

#undef EVAL
#undef DERIV
#undef NEWT
#undef FIND

} // namespace edge
