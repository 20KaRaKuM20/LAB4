// Проєкт 2. ЯВНЕ зв'язування з PolySolverDLL.
// НЕ використовуємо PolySolverCAPI.h і PolySolverDLL.lib.
// DLL завантажується вручну через LoadLibrary(), адреси функцій - через GetProcAddress().

#include <windows.h>
#include <cstdio>
#include <initializer_list>
#include <cstring>
#include "../common/EdgeCaseTests.h"
#include <cstddef>

// Власні типи вказівників на функції (сигнатури взяті з документації SDK)
typedef double (*PolyEvaluateFn)(const double* coeffs, size_t n, double x);
typedef double (*PolyDerivativeFn)(const double* coeffs, size_t n, double x);
typedef int    (*PolyNewtonRootFn)(const double* coeffs, size_t n, double x0,
                                   double tol, int max_iter, double* out_root);
typedef int    (*PolyFindRootsFn)(const double* coeffs, size_t n,
                                  double x_min, double x_max, double step,
                                  double tol, int max_iter,
                                  double* out_roots, size_t out_cap, size_t* out_count);

int main(int argc, char* argv[])
{
    SetConsoleOutputCP(CP_UTF8);
    // Режими: без аргументів - усе; --demo - лише демонстрація; --edge - лише граничні випадки
    const bool onlyDemo = argc > 1 && std::strcmp(argv[1], "--demo") == 0;
    const bool onlyEdge = argc > 1 && std::strcmp(argv[1], "--edge") == 0;
    if (onlyEdge && argc > 2) edge::Filter() = argv[2];   // напр. --edge ED
    std::printf("=== Проєкт 2: явне зв'язування (LoadLibrary + GetProcAddress) ===\n\n");

    // 1. Завантажуємо DLL під час виконання
    HMODULE hDll = LoadLibraryW(L"PolySolverDLL.dll");
    if (!hDll)
    {
        std::printf("Помилка LoadLibrary, код %lu. Чи лежить PolySolverDLL.dll поруч з .exe?\n",
                    GetLastError());
        return 1;
    }
    std::printf("LoadLibrary: PolySolverDLL.dll завантажено (HMODULE = %p)\n", (void*)hDll);

    // 2. Отримуємо адреси функцій за іменами (функції експортовані як extern "C")
    auto poly_evaluate    = reinterpret_cast<PolyEvaluateFn>  (GetProcAddress(hDll, "poly_evaluate"));
    auto poly_derivative  = reinterpret_cast<PolyDerivativeFn>(GetProcAddress(hDll, "poly_derivative"));
    auto poly_newton_root = reinterpret_cast<PolyNewtonRootFn>(GetProcAddress(hDll, "poly_newton_root"));
    auto poly_find_roots  = reinterpret_cast<PolyFindRootsFn> (GetProcAddress(hDll, "poly_find_roots"));

    if (!poly_evaluate || !poly_derivative || !poly_newton_root || !poly_find_roots)
    {
        std::printf("Помилка GetProcAddress: не знайдено одну з функцій (код %lu)\n", GetLastError());
        FreeLibrary(hDll);
        return 2;
    }
    std::printf("GetProcAddress: усі 4 функції знайдено\n");
    std::printf("  poly_evaluate    -> %p\n", (void*)poly_evaluate);
    std::printf("  poly_derivative  -> %p\n", (void*)poly_derivative);
    std::printf("  poly_newton_root -> %p\n", (void*)poly_newton_root);
    std::printf("  poly_find_roots  -> %p\n\n", (void*)poly_find_roots);

    // 3. Викликаємо через вказівники - ті самі тести, що й у Проєкті 1
    if (!onlyEdge)
    {
    const double coeffs[] = { -6.0, 11.0, -6.0, 1.0 };   // x^3 - 6x^2 + 11x - 6
    const size_t n = sizeof(coeffs) / sizeof(coeffs[0]);
    std::printf("P(x) = x^3 - 6x^2 + 11x - 6\n\n");

    for (double x : { 0.0, 1.0, 2.5, 4.0 })
        std::printf("poly_evaluate  : P(%.1f)  = %.4f\n", x, poly_evaluate(coeffs, n, x));
    for (double x : { 0.0, 2.0 })
        std::printf("poly_derivative: P'(%.1f) = %.4f\n", x, poly_derivative(coeffs, n, x));

    double root = 0.0;
    int rc = poly_newton_root(coeffs, n, 3.7, 1e-10, 100, &root);
    std::printf("\npoly_newton_root(x0 = 3.7): код = %d, корінь = %.10f\n", rc, root);

    double roots[10] = {};
    size_t count = 0;
    rc = poly_find_roots(coeffs, n, -10.0, 10.0, 0.1, 1e-10, 100, roots, 10, &count);
    std::printf("\npoly_find_roots на [-10; 10]: код = %d, знайдено %zu корен(і/ів)\n", rc, count);
    for (size_t i = 0; i < count; ++i)
        std::printf("  x%zu = %.10f   (P(x) = %.2e)\n", i + 1, roots[i], poly_evaluate(coeffs, n, roots[i]));

    rc = poly_newton_root(nullptr, 0, 1.0, 1e-10, 100, &root);
    std::printf("\nНекоректні аргументи -> код = %d (очікується помилка)\n", rc);

    } // !onlyEdge

    if (!onlyDemo)
    {
        // Вказівники з GetProcAddress передаються в спільний набір тестів
        const PolyApi api{ poly_evaluate, poly_derivative, poly_newton_root, poly_find_roots };
        const edge::Stats st = edge::RunAll(api);
        if (st.hang > 0)
        {
            // Потік, зупинений TerminateThread, міг залишити DLL у невизначеному стані,
            // тому FreeLibrary не викликаємо - ОС звільнить модуль при завершенні процесу.
            std::printf("\nFreeLibrary пропущено: був завислий виклик усередині DLL.\n");
            std::fflush(stdout);
            ExitProcess(0);
        }
    }

    // 4. Вивантажуємо DLL
    FreeLibrary(hDll);
    std::printf("\nFreeLibrary: DLL вивантажено. Готово.\n");
    return 0;
}
