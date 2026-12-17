#!/bin/sh
# Прогон тестов: для каждого каталога tests/cases/<имя>/ запускается программа
# на input.txt, затем сравниваются архивный файл и вывод на экран с эталонами.
# Запуск из корня репозитория:  make test
BIN=./archive
TMP=$(mktemp -d)
pass=0
fail=0

for dir in tests/cases/*/; do
    name=$(basename "$dir")
    "$BIN" "$dir/input.txt" "$TMP/archive.txt" > "$TMP/stdout.txt" 2> /dev/null
    if diff -q "$dir/expected_archive.txt" "$TMP/archive.txt" > /dev/null &&
       diff -q "$dir/expected_stdout.txt" "$TMP/stdout.txt" > /dev/null; then
        echo "PASS  $name"
        pass=$((pass + 1))
    else
        echo "FAIL  $name"
        diff "$dir/expected_archive.txt" "$TMP/archive.txt"
        diff "$dir/expected_stdout.txt" "$TMP/stdout.txt"
        fail=$((fail + 1))
    fi
done

rm -rf "$TMP"
echo "Итого: пройдено $pass, провалено $fail"
[ "$fail" -eq 0 ]
