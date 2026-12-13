"""Build the three-page benchmark PDF from the raw CSV."""
import argparse
import csv
from collections import defaultdict
from statistics import median

import matplotlib

matplotlib.use("Agg")

from matplotlib import pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from matplotlib.ticker import FixedLocator, FuncFormatter, NullLocator

COLORS = ("#1A6090", "#AF4925", "#277251")
INK = "#162A3C"
MUTED = "#415468"


def load_results(path):
    results = defaultdict(lambda: defaultdict(list))
    skipped = set()
    with open(path, newline="", encoding="utf-8") as file:
        for row in csv.DictReader(file):
            size = int(row["size"])
            if row["status"] == "ok":
                results[row["operation"]][size].append(
                    (float(row["elapsed_ms"]), int(row["work_items"]))
                )
            elif row["status"] == "skipped":
                skipped.add(size)
    if not results:
        raise ValueError("CSV не содержит выполненных замеров")
    return results, skipped


def draw_series(ax, results, series, title, *, normalize=False):
    for color, (operation, label) in zip(COLORS, series):
        sizes = sorted(results[operation])
        groups = [results[operation][size] for size in sizes]
        times = [[ms * 1_000_000 / work if normalize else ms for ms, work in group]
                 for group in groups]
        centers = [median(group) for group in times]
        error = [[center - min(group) for center, group in zip(centers, times)],
                 [max(group) - center for center, group in zip(centers, times)]]
        ax.errorbar(sizes, centers, yerr=error, fmt="o-", color=color, label=label,
                    linewidth=1.6, markersize=4.5, capsize=3)
    ax.set_xscale("log")
    ax.set_yscale("log")
    sizes = sorted({size for operation, _ in series for size in results[operation]})
    ax.xaxis.set_major_locator(FixedLocator(sizes))
    ax.xaxis.set_minor_locator(NullLocator())
    ax.xaxis.set_major_formatter(FuncFormatter(short_size))
    ax.set_title(title, loc="left", fontsize=13, fontweight="semibold", pad=10)
    ax.set_xlabel("Узлов в исходном дереве")
    ax.set_ylabel("нс / запрос" if normalize else "мс / серия")
    ax.tick_params(labelsize=9)
    ax.grid(which="major", color="#C9D3DC", linewidth=0.65)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("bottom", "left"):
        ax.spines[side].set_color("#8BA0B2")
    if len(series) > 1:
        ax.legend(loc="upper left", frameon=False, fontsize=9)


def short_size(value, _position=None):
    if value >= 1_000_000:
        return f"{value / 1_000_000:g} млн"
    if value >= 1_000:
        return f"{value / 1_000:g} тыс."
    return f"{value:g}"


def save_page(pdf, results, title, description, panels, skipped):
    rows = (len(panels) + 1) // 2
    fig, axes = plt.subplots(rows, 2, figsize=(11.7, 8.3), squeeze=False)
    fig.subplots_adjust(left=0.095, right=0.97, top=0.83, bottom=0.13, wspace=0.33, hspace=0.56)
    fig.text(0.055, 0.94, title, fontsize=22, fontweight="bold", color=INK)
    fig.text(0.055, 0.884, description, fontsize=11, color=MUTED)
    for axis, (panel_title, series, normalize) in zip(axes.flat, panels):
        draw_series(axis, results, series, panel_title, normalize=normalize)
    absent = ", ".join(short_size(size) for size in sorted(skipped))
    note = "Точка — медиана, усики — минимум и максимум. Обе оси логарифмические."
    if absent:
        note += f"  Пропущено по лимиту: {absent}."
    fig.text(0.055, 0.046, note, fontsize=9, color=MUTED)
    pdf.savefig(fig)
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv")
    parser.add_argument("pdf")
    args = parser.parse_args()
    results, skipped = load_results(args.csv)

    plt.rcParams.update({
        "font.family": "DejaVu Sans", "text.color": INK,
        "axes.labelcolor": INK, "axes.titlecolor": INK,
        "xtick.color": MUTED, "ytick.color": MUTED,
    })
    base = [("insert", "Вставка"), ("find_mix", "Поиск"), ("erase", "Удаление")]
    with PdfPages(args.pdf, metadata={"Title": "ЛР №1. Замеры операций AVL"}) as pdf:
        save_page(pdf, results, "Базовые операции AVL",
                  "Серия из N вставок, N поисков (половина с попаданием) или N удалений.",
                  [("Полная серия", base, False), ("Среднее время запроса в серии", base, True)],
                  skipped)
        save_page(pdf, results, "Обход, прошивка и функциональные операции",
                  "Проходы по всему дереву, изменение знака и отбор чётных ключей.",
                  [
                      ("Проходы", [("walk", "КЛП с копированием"), ("reduce", "Свёртка ЛКП")], False),
                      ("Прошивка", [("thread_build", "Построение ЛКП"), ("thread_walk", "Чтение цепочки")], False),
                      ("Map со сменой знака", [("map", "Map")], False),
                      ("Where по чётности", [("where", "Where")], False),
                  ], skipped)
        save_page(pdf, results, "Снимки и поддеревья",
                  "Для извлечения и поиска образец — левая ветвь корня исходного дерева.",
                  [
                      ("Запись снимка", [("serialize", "Запись")], False),
                      ("Чтение снимка", [("deserialize", "Чтение")], False),
                      ("Извлечение поддерева", [("subtree_copy", "Извлечение")], False),
                      ("Структурный поиск поддерева", [("subtree_match", "Поиск")], False),
                  ], skipped)


if __name__ == "__main__":
    main()
