#!/bin/sh

# Проверка файла
if [ -z "$1" ]; then
    echo "Ошибка: Не указан исходный файл." >&2
    exit 1
fi

File="$1"

# Имя результата из Output:
Out=$(grep -m1 'Output:' "$File" | sed 's/.*Output:[[:space:]]*//')

if [ -z "$Out" ]; then
    echo "Ошибка: не найден 'Output:'" >&2
    exit 2
fi

# Временный каталог + удаление при любом выходе/сигнале
Tmp=$(mktemp -d)
trap 'rm -rf "$Tmp"; exit 1' EXIT HUP INT QUIT TERM

# Сборка внутри temp
cp "$File" "$Tmp/"
Base=$(basename "$File")

case "$File" in
#    *.c)            cc  -o "$Tmp/$Out" "$Tmp/$Base" || exit 3 ;;
    *.cpp|*.cc|*.cxx) c++ -o "$Tmp/$Out" "$Tmp/$Base" || exit 3 ;;
    *.tex)          (cd "$Tmp" && pdflatex -interaction=nonstopmode -jobname="$Out" "$Base") || exit 3
                    Out="$Out.pdf" ;;
    *)              echo "Ошибка: неизвестный тип файла" >&2; exit 4 ;;
esac

# Результат — рядом с исходником
mv "$Tmp/$Out" "$(dirname "$File")/"