/*
 * Курсовой проект: формирование и анализ архива событий инфраструктуры.
 * Вариант 35. Сервис аутентификации. Уровень 2 (средний).
 *
 * Формат сообщения : час:минута node requests failures (пример: 10:15 03 87 64)
 * Регламент        : через 30 минут ИЛИ при заполнении буфера на 80%
 * Дубликат         : совпали node и requests (основной показатель)
 * Поиск            : запись с максимальным requests
 * Сортировка       : по времени по возрастанию
 *
 * Запуск: ./archive [входной_файл|-] [архивный_файл]
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- Константы варианта ---------- */

#ifndef MAX_EVENTS
#define MAX_EVENTS 10              /* вместимость оперативного буфера */
#endif
#define ARCHIVE_INTERVAL_MIN 30    /* регламент: интервал, минут */
#define FILL_PERCENT 80            /* регламент: заполнение буфера, % */
#define LINE_SIZE 128              /* максимальная длина входной строки */
#define DEFAULT_ARCHIVE "archive.txt"

#define ARCHIVE_BY_TIME 1          /* причина: прошло 30 минут */
#define ARCHIVE_BY_FILL 2          /* причина: буфер заполнен на 80% */

#define READ_OK 1                  /* readEvent: событие прочитано */
#define READ_EOF 0                 /* readEvent: конец входных данных */
#define READ_INVALID (-1)          /* readEvent: строка некорректна */

/* ---------- Типы данных ---------- */

typedef struct {
    int h;          /* час, 0..23 */
    int m;          /* минута, 0..59 */
    int node;       /* номер узла сервиса аутентификации */
    int requests;   /* число запросов на аутентификацию (основной показатель) */
    int failures;   /* число неуспешных попыток (второй показатель) */
} Event;

typedef struct {
    int received;       /* корректных сообщений получено */
    int invalid;        /* некорректных строк пропущено */
    int beforeFilter;   /* записей до удаления дубликатов */
    int duplicates;     /* удалено дубликатов */
    int written;        /* записано в архив */
    int periods;        /* число архивных периодов */
} Stats;

/* ---------- Объявления функций ---------- */

int parseEvent(const char *line, Event *ev);
int readEvent(FILE *in, Event *ev, int *lineNo);
int toMinutes(const Event *ev);
int bufferSpanMinutes(const Event *buf, int count);
int shouldArchive(const Event *buf, int count, int maxEvents);
int addEvent(Event *buf, int *count, int maxEvents, const Event *ev);
int isDuplicate(const Event *a, const Event *b);
int filterDuplicates(const Event *src, int n, Event *dst);
int compareByTime(const void *a, const void *b);
void sortEvents(Event *buf, int n);
int findMaxRequests(const Event *buf, int n);
int writeArchive(FILE *out, const Event *buf, int n);
int archivePeriod(const Event *buf, int count, FILE *out, Stats *st,
                  Event *maxEv);
void printPeriodReport(int period, int reason, int before, int written,
                       const Event *maxEv);
void printTotalReport(const Stats *st);

/* ---------- Главная функция ---------- */

int main(int argc, char *argv[])
{
    const char *inName = (argc > 1) ? argv[1] : "-";
    const char *outName = (argc > 2) ? argv[2] : DEFAULT_ARCHIVE;
    FILE *in = stdin;
    FILE *out;
    Event buffer[MAX_EVENTS];
    Event ev;
    Event maxEv;
    Stats st = {0, 0, 0, 0, 0, 0};
    int count = 0;
    int lineNo = 0;
    int status;
    int reason;
    int written;

    if (strcmp(inName, "-") != 0) {
        in = fopen(inName, "r");
        if (in == NULL) {
            fprintf(stderr, "Ошибка: не удалось открыть входной файл \"%s\"\n",
                    inName);
            return 1;
        }
    } else {
        fprintf(stderr, "Чтение со стандартного ввода "
                        "(формат: ЧЧ:ММ node requests failures).\n"
                        "Конец ввода: Ctrl+D (Linux/macOS) "
                        "или Ctrl+Z, Enter (Windows).\n");
    }

    out = fopen(outName, "w");
    if (out == NULL) {
        fprintf(stderr, "Ошибка: не удалось создать архивный файл \"%s\"\n",
                outName);
        if (in != stdin) {
            fclose(in);
        }
        return 1;
    }

    printf("Архив событий инфраструктуры. Вариант 35: сервис аутентификации\n");
    printf("Регламент: %d мин ИЛИ заполнение %d%% (буфер %d записей)\n\n",
           ARCHIVE_INTERVAL_MIN, FILL_PERCENT, MAX_EVENTS);

    while ((status = readEvent(in, &ev, &lineNo)) != READ_EOF) {
        if (status == READ_INVALID) {
            st.invalid++;
            fprintf(stderr, "Строка %d: некорректное сообщение, пропущено\n",
                    lineNo);
            continue;
        }
        st.received++;

        if (!addEvent(buffer, &count, MAX_EVENTS, &ev)) {
            /* при FILL_PERCENT <= 100 буфер архивируется до заполнения */
            fprintf(stderr, "Ошибка: переполнение буфера\n");
            return 1;
        }

        reason = shouldArchive(buffer, count, MAX_EVENTS);
        if (reason != 0) {
            written = archivePeriod(buffer, count, out, &st, &maxEv);
            if (written < 0) {
                fprintf(stderr, "Ошибка записи архива\n");
                return 1;
            }
            st.periods++;
            printPeriodReport(st.periods, reason, count, written, &maxEv);
            count = 0;
        }
    }

    if (count > 0) {
        /* конец входных данных: архивируем остаток буфера */
        written = archivePeriod(buffer, count, out, &st, &maxEv);
        if (written < 0) {
            fprintf(stderr, "Ошибка записи архива\n");
            return 1;
        }
        st.periods++;
        printPeriodReport(st.periods, 0, count, written, &maxEv);
        count = 0;
    }

    printTotalReport(&st);

    if (in != stdin) {
        fclose(in);
    }
    if (fclose(out) != 0) {
        fprintf(stderr, "Ошибка закрытия архивного файла\n");
        return 1;
    }
    return 0;
}

/* ---------- Определения функций ---------- */

/*
 * Разбирает строку "ЧЧ:ММ node requests failures" в структуру Event.
 * Принимает: line - строка сообщения, ev - куда записать результат.
 * Возвращает: 1 - строка корректна, 0 - формат или значения неверны.
 */
int parseEvent(const char *line, Event *ev)
{
    int h, m, node, requests, failures;
    int used = 0;

    if (line == NULL || ev == NULL) {
        return 0;
    }
    if (sscanf(line, "%d:%d %d %d %d %n",
               &h, &m, &node, &requests, &failures, &used) != 5) {
        return 0;
    }
    if (line[used] != '\0') {
        return 0;                       /* после полей есть лишние символы */
    }
    if (h < 0 || h > 23 || m < 0 || m > 59) {
        return 0;                       /* недопустимое время */
    }
    if (node < 0 || requests < 0 || failures < 0 || failures > requests) {
        return 0;                       /* отрицательные; failures > requests */
    }
    ev->h = h;
    ev->m = m;
    ev->node = node;
    ev->requests = requests;
    ev->failures = failures;
    return 1;
}

/*
 * Читает из потока следующее непустое сообщение и разбирает его.
 * Принимает: in - входной поток, ev - куда записать событие,
 *            lineNo - счётчик строк (+1 на каждую прочитанную строку).
 * Возвращает: READ_OK, READ_EOF (данных больше нет) или
 *             READ_INVALID (строка некорректна).
 */
int readEvent(FILE *in, Event *ev, int *lineNo)
{
    char line[LINE_SIZE];
    size_t len;
    int c;
    int onlySpaces;
    size_t i;

    if (in == NULL || ev == NULL || lineNo == NULL) {
        return READ_EOF;
    }
    while (fgets(line, sizeof line, in) != NULL) {
        (*lineNo)++;
        len = strlen(line);
        if (len > 0 && line[len - 1] != '\n' && !feof(in)) {
            /* строка длиннее буфера: дочитываем её остаток и отбрасываем */
            while ((c = fgetc(in)) != EOF && c != '\n') {
                ;
            }
            return READ_INVALID;
        }
        onlySpaces = 1;
        for (i = 0; line[i] != '\0'; i++) {
            if (line[i] != ' ' && line[i] != '\t' &&
                line[i] != '\r' && line[i] != '\n') {
                onlySpaces = 0;
                break;
            }
        }
        if (onlySpaces) {
            continue;                   /* пустые строки игнорируются */
        }
        return parseEvent(line, ev) ? READ_OK : READ_INVALID;
    }
    return READ_EOF;
}

/*
 * Переводит время события в минуты от начала суток.
 * Принимает: ev - событие. Возвращает: h * 60 + m.
 */
int toMinutes(const Event *ev)
{
    return ev->h * 60 + ev->m;
}

/*
 * Считает размах времени событий буфера (максимум - минимум), в минутах.
 * Принимает: buf - буфер, count - число записей.
 * Возвращает: размах в минутах; 0 для пустого буфера или одной записи.
 */
int bufferSpanMinutes(const Event *buf, int count)
{
    int i, t;
    int minT, maxT;

    if (buf == NULL || count <= 0) {
        return 0;
    }
    minT = maxT = toMinutes(&buf[0]);
    for (i = 1; i < count; i++) {
        t = toMinutes(&buf[i]);
        if (t < minT) {
            minT = t;
        }
        if (t > maxT) {
            maxT = t;
        }
    }
    return maxT - minT;
}

/*
 * Проверяет регламент: прошло >= 30 минут ИЛИ буфер заполнен >= 80%.
 * Принимает: buf - буфер, count - число записей, maxEvents - вместимость.
 * Возвращает: 0 - архивировать рано; иначе маску причин
 *             ARCHIVE_BY_TIME (1) и/или ARCHIVE_BY_FILL (2).
 */
int shouldArchive(const Event *buf, int count, int maxEvents)
{
    int reason = 0;

    if (buf == NULL || count <= 0 || maxEvents <= 0) {
        return 0;
    }
    if (bufferSpanMinutes(buf, count) >= ARCHIVE_INTERVAL_MIN) {
        reason |= ARCHIVE_BY_TIME;
    }
    if (count * 100 >= FILL_PERCENT * maxEvents) {
        reason |= ARCHIVE_BY_FILL;
    }
    return reason;
}

/*
 * Добавляет событие в конец буфера.
 * Принимает: buf - буфер, count - указатель на число записей (увеличивается),
 *            maxEvents - вместимость, ev - добавляемое событие.
 * Возвращает: 1 - добавлено, 0 - буфер полон или аргументы неверны.
 */
int addEvent(Event *buf, int *count, int maxEvents, const Event *ev)
{
    if (buf == NULL || count == NULL || ev == NULL) {
        return 0;
    }
    if (*count < 0 || *count >= maxEvents) {
        return 0;
    }
    buf[*count] = *ev;
    (*count)++;
    return 1;
}

/*
 * Критерий дубликата варианта 35: совпадают node и requests
 * (время и failures не учитываются).
 * Принимает: a, b - сравниваемые события. Возвращает: 1 - дубликат, 0 - нет.
 */
int isDuplicate(const Event *a, const Event *b)
{
    return a->node == b->node && a->requests == b->requests;
}

/*
 * Копирует в dst записи из src без дубликатов; из группы дубликатов остаётся
 * первая по порядку поступления. Исходный массив src не меняется.
 * Принимает: src - исходный буфер, n - число записей, dst - массив результата
 *            (не меньше n элементов).
 * Возвращает: число записей в dst.
 */
int filterDuplicates(const Event *src, int n, Event *dst)
{
    int i, j;
    int k = 0;
    int dup;

    if (src == NULL || dst == NULL || n <= 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        dup = 0;
        for (j = 0; j < k; j++) {
            if (isDuplicate(&src[i], &dst[j])) {
                dup = 1;
                break;
            }
        }
        if (!dup) {
            dst[k++] = src[i];
        }
    }
    return k;
}

/*
 * Функция сравнения для qsort: время по возрастанию; при равном времени
 * по node, затем по requests, затем по failures (порядок однозначный).
 * Принимает: a, b - указатели на Event. Возвращает: <0, 0 или >0.
 */
int compareByTime(const void *a, const void *b)
{
    const Event *x = (const Event *)a;
    const Event *y = (const Event *)b;
    int tx = toMinutes(x);
    int ty = toMinutes(y);

    if (tx != ty) {
        return (tx > ty) - (tx < ty);
    }
    if (x->node != y->node) {
        return (x->node > y->node) - (x->node < y->node);
    }
    if (x->requests != y->requests) {
        return (x->requests > y->requests) - (x->requests < y->requests);
    }
    return (x->failures > y->failures) - (x->failures < y->failures);
}

/*
 * Сортирует массив событий по времени по возрастанию (qsort + compareByTime).
 * Принимает: buf - массив, n - число записей. Ничего не возвращает.
 */
void sortEvents(Event *buf, int n)
{
    if (buf == NULL || n < 2) {
        return;
    }
    qsort(buf, (size_t)n, sizeof(Event), compareByTime);
}

/*
 * Ищет запись с максимальным requests; при равенстве берётся первая в массиве.
 * Принимает: buf - массив, n - число записей.
 * Возвращает: индекс найденной записи или -1, если массив пуст.
 */
int findMaxRequests(const Event *buf, int n)
{
    int i;
    int best;

    if (buf == NULL || n <= 0) {
        return -1;
    }
    best = 0;
    for (i = 1; i < n; i++) {
        if (buf[i].requests > buf[best].requests) {
            best = i;
        }
    }
    return best;
}

/*
 * Записывает события в архивный файл строками "ЧЧ:ММ node requests failures".
 * Принимает: out - открытый файл, buf - записи, n - их число.
 * Возвращает: число записанных строк или -1 при ошибке записи.
 */
int writeArchive(FILE *out, const Event *buf, int n)
{
    int i;

    if (out == NULL || buf == NULL || n < 0) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        if (fprintf(out, "%02d:%02d %02d %d %d\n", buf[i].h, buf[i].m,
                    buf[i].node, buf[i].requests, buf[i].failures) < 0) {
            return -1;
        }
    }
    return n;
}

/*
 * Обрабатывает накопленный буфер и записывает архив:
 * удаление дубликатов -> сортировка по времени -> поиск максимума -> запись.
 * Исходный буфер buf не изменяется (работа идёт с копией).
 * Принимает: buf, count - буфер и число записей; out - архивный файл;
 *            st - общая статистика (обновляется); maxEv - сюда копируется
 *            запись с максимальным requests.
 * Возвращает: число записей, записанных в архив; -1 при ошибке.
 */
int archivePeriod(const Event *buf, int count, FILE *out, Stats *st,
                  Event *maxEv)
{
    Event work[MAX_EVENTS];
    int k, idx, written;

    if (buf == NULL || out == NULL || st == NULL || maxEv == NULL) {
        return -1;
    }
    if (count < 0 || count > MAX_EVENTS) {
        return -1;
    }
    if (count == 0) {
        return 0;                       /* пустой буфер: нечего архивировать */
    }
    k = filterDuplicates(buf, count, work);
    sortEvents(work, k);
    idx = findMaxRequests(work, k);
    if (idx >= 0) {
        *maxEv = work[idx];
    }
    written = writeArchive(out, work, k);
    if (written < 0) {
        return -1;
    }
    st->beforeFilter += count;
    st->duplicates += count - k;
    st->written += written;
    return written;
}

/*
 * Печатает отчёт об одном архивном периоде.
 * Принимает: period - номер периода, reason - маска причин (0 - конец данных),
 *            before - записей до фильтрации, written - записано,
 *            maxEv - запись с максимальным requests.
 */
void printPeriodReport(int period, int reason, int before, int written,
                       const Event *maxEv)
{
    printf("--- Период %d (", period);
    if (reason == 0) {
        printf("конец данных");
    } else {
        if (reason & ARCHIVE_BY_TIME) {
            printf("прошло %d мин", ARCHIVE_INTERVAL_MIN);
        }
        if ((reason & ARCHIVE_BY_TIME) && (reason & ARCHIVE_BY_FILL)) {
            printf(" и ");
        }
        if (reason & ARCHIVE_BY_FILL) {
            printf("заполнение %d%%", FILL_PERCENT);
        }
    }
    printf(") ---\n");
    printf("Записей до фильтрации: %d\n", before);
    printf("Удалено дубликатов:    %d\n", before - written);
    printf("Записано в архив:      %d\n", written);
    if (written > 0 && maxEv != NULL) {
        printf("Максимум requests:     %02d:%02d %02d %d %d\n", maxEv->h,
               maxEv->m, maxEv->node, maxEv->requests, maxEv->failures);
    }
    printf("\n");
}

/*
 * Печатает итоговую статистику за весь запуск.
 * Принимает: st - накопленная статистика.
 */
void printTotalReport(const Stats *st)
{
    printf("=== Итого ===\n");
    printf("Получено сообщений:           %d\n", st->received);
    printf("Некорректных строк:           %d\n", st->invalid);
    printf("Записей до фильтрации:        %d\n", st->beforeFilter);
    printf("Отброшено как дубликаты:      %d\n", st->duplicates);
    printf("Записано в архив:             %d\n", st->written);
    printf("Архивных периодов:            %d\n", st->periods);
}
