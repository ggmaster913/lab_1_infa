# ЛР №1. AVL-дерево поиска

Шаблонное бинарное дерево поиска на C++17 с консольным интерфейсом для целых чисел и строк. Дерево хранит уникальные ключи и поддерживает AVL-балансировку, шесть обходов, прошивку, работу с поддеревьями и сохранение формы в строковый снимок. Выбранные пункты задания дают 26 баллов.

Дизайн описан в файле [Дизайн ЛР 1.docx](%D0%94%D0%B8%D0%B7%D0%B0%D0%B9%D0%BD%20%D0%9B%D0%A0%201.docx).

## Сборка и запуск

Нужны CMake 3.20 или новее и компилятор с поддержкой C++17.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/avl_console
```

При включённых тестах CMake использует установленный Google Test или загружает его исходники.

## Консоль

1. В главном меню выберите **1. Целые числа**.
2. Выберите **1. Ввести набор**, укажите размер `5` и введите `4 2 6 1 3`.
3. Пункт **3** покажет форму дерева и ключи в порядке `1 2 3 4 6`. Пункт **5** ищет ключ.
4. В пункте **8** введите `ЛКП`, чтобы построить прошивку, затем выберите **9** для прохода по ней.
5. Пункт **10** выдаёт снимок дерева. Чтобы восстановить форму, в пункте **11** введите тот же шаблон и полученный снимок.

## Тесты и память

Обычная сборка и сборка с ASan/UBSan прошли по 18 тестов. Отдельная проверка macOS `leaks` показала 0 утечек и 0 потерянных байт.

```sh
cmake -S . -B build-san -DCMAKE_BUILD_TYPE=Debug -DENABLE_SANITIZERS=ON
cmake --build build-san --parallel
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 ctest --test-dir build-san --output-on-failure
MallocStackLogging=1 /usr/bin/leaks --atExit -- ./build/avl_tests
```

## Замеры

В Release измерены 13 операций на семи размерах от 10 тыс. до 10 млн узлов, по три повтора с seed `42`. Размер 100 млн помечен как пропущенный по лимиту. Время подготовки входа и вывода результатов исключено из замеров.

- [Исходные измерения в CSV](results/benchmark.csv)
- [Графики](results/benchmark.pdf)

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build-release --parallel
./build-release/avl_bench build-release/benchmark.csv 10000000 42 3
python3 bench/plot_results.py build-release/benchmark.csv build-release/benchmark.pdf
```

Для построения графиков нужен Matplotlib.
