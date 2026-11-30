// Проєкт 1. НЕЯВНЕ зв'язування з PolySolverDLL.
// Підключаємо заголовок SDK, лінкуємо PolySolverDLL.lib (див. CMakeLists.txt)
// і викликаємо функції напряму - DLL завантажує сам Windows під час старту програми.

#include <windows.h>
#include <cstdio>
#include <initializer_list>
#include <cstring>
#include "../common/EdgeCaseTests.h"
#include "PolySolverCAPI.h"

int main(int argc, char* argv[])
{
    SetConsoleOutputCP(CP_UTF8);
    // Режими: без аргументів - усе; --demo - лише демонстрація; --edge - лише граничні випадки
    const bool onlyDemo = argc > 1 && std::strcmp(argv[1], "--demo") == 0;
    const bool onlyEdge = argc > 1 && std::strcmp(argv[1], "--edge") == 0;
    if (onlyEdge && argc > 2) edge::Filter() = argv[2];   // напр. --edge ED
    std::printf("=== Проєкт 1: неявне зв'язування (.h + .lib) ===\n");

    if (!onlyEdge)
    {
    std::printf("\n");

    // P(x) = x^3 - 6x^2 + 11x - 6 = (x-1)(x-2)(x-3)
    // Коефіцієнти від вільного члена: c0 + c1*x + c2*x^2 + c3*x^3
    const double coeffs[] = { -6.0, 11.0, -6.0, 1.0 };
    const size_t n = sizeof(coeffs) / sizeof(coeffs[0]);

    std::printf("P(x) = x^3 - 6x^2 + 11x - 6\n\n");

    // 1. poly_evaluate
    for (double x : { 0.0, 1.0, 2.5, 4.0 })
        std::printf("poly_evaluate  : P(%.1f)  = %.4f\n", x, poly_evaluate(coeffs, n, x));

    // 2. poly_derivative
    for (double x : { 0.0, 2.0 })
        std::printf("poly_derivative: P'(%.1f) = %.4f\n", x, poly_derivative(coeffs, n, x));

    // 3. poly_newton_root
    double root = 0.0;
    int rc = poly_newton_root(coeffs, n, 3.7, 1e-10, 100, &root);
    std::printf("\npoly_newton_root(x0 = 3.7): код = %d, корінь = %.10f\n", rc, root);

    // 4. poly_find_roots
    double roots[10] = {};
    size_t count = 0;
    rc = poly_find_roots(coeffs, n, -10.0, 10.0, 0.1, 1e-10, 100, roots, 10, &count);
    std::printf("\npoly_find_roots на [-10; 10]: код = %d, знайдено %zu корен(і/ів)\n", rc, count);
    for (size_t i = 0; i < count; ++i)
        std::printf("  x%zu = %.10f   (P(x) = %.2e)\n", i + 1, roots[i], poly_evaluate(coeffs, n, roots[i]));

    // Перевірка обробки помилок: nullptr замість масиву
    rc = poly_newton_root(nullptr, 0, 1.0, 1e-10, 100, &root);
    std::printf("\nНекоректні аргументи -> код = %d (очікується помилка)\n", rc);

    } // !onlyEdge

    if (!onlyDemo)
    {
        // Ті самі імпортовані функції, передані в спільний набір тестів
        const PolyApi api{ poly_evaluate, poly_derivative, poly_newton_root, poly_find_roots };
        edge::RunAll(api);
    }

    std::printf("\nГотово.\n");
    std::fflush(stdout);
    ExitProcess(0);   // завершення без очікування примусово зупинених тест-потоків
}
