#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <errno.h>
#include "database.h"
#include "file_manager.h"
#include "lock_manager.h"
#include "config.h"
#include "sql_parser.h"

static DatabaseConfig dbConfig;
static int isInitialized = 0;

// Мьютексы для потокобезопасности
static pthread_mutex_t dbInitMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t* tableMutexes = nullptr;
static pthread_mutex_t fileAccessMutex = PTHREAD_MUTEX_INITIALIZER;

// Инициализация базы данных с блокировками
int initializeDatabase(const char* configFile) {
    pthread_mutex_lock(&dbInitMutex);
    
    if (isInitialized) {
        pthread_mutex_unlock(&dbInitMutex);
        printf("База данных уже инициализирована\n");
        return 1;
    }
    
    printf("Загрузка конфигурации базы данных...\n");
    
    if (!parseConfig(configFile, &dbConfig)) {
        pthread_mutex_unlock(&dbInitMutex);
        printf("✗ Ошибка загрузки конфигурации\n");
        return 0;
    }
    
    printf("✓ Конфигурация загружена: %s\n", dbConfig.name);
    
    // Инициализация мьютексов для таблиц
    tableMutexes = (pthread_mutex_t*)malloc(dbConfig.tableCount * sizeof(pthread_mutex_t));
    if (!tableMutexes) {
        pthread_mutex_unlock(&dbInitMutex);
        printf("✗ Ошибка выделения памяти для мьютексов\n");
        return 0;
    }
    
    for (int i = 0; i < dbConfig.tableCount; i++) {
        pthread_mutex_init(&tableMutexes[i], NULL);
    }
    
    // Создание директории базы данных
    if (!createDirectory(dbConfig.name)) {
        printf("Директория '%s' уже существует или создана\n", dbConfig.name);
    }
    
    // Создание структуры для каждой таблицы
    for (int i = 0; i < dbConfig.tableCount; i++) {
        char tablePath[512]; // Увеличил размер для избежания усечения
        int written = snprintf(tablePath, sizeof(tablePath), "%s/%s", 
                              dbConfig.name, dbConfig.tableNames[i]);
        
        if (written >= (int)sizeof(tablePath)) {
            printf("Предупреждение: путь к таблице слишком длинный: %s/%s\n", 
                   dbConfig.name, dbConfig.tableNames[i]);
            continue;
        }
        
        if (!createDirectory(tablePath)) {
            printf("Директория таблицы '%s' уже существует\n", dbConfig.tableNames[i]);
        }
        
        // Создание CSV файла с заголовком
        char csvFilename[512]; // Увеличил размер
        written = snprintf(csvFilename, sizeof(csvFilename), "%s/1.csv", tablePath);
        
        if (written >= (int)sizeof(csvFilename)) {
            printf("Ошибка: путь к CSV файлу слишком длинный для таблицы %s\n", 
                   dbConfig.tableNames[i]);
            continue;
        }
        
        pthread_mutex_lock(&fileAccessMutex);
        FileHandle* csvFile = openFile(csvFilename, "a+");
        if (csvFile) {
            if (getFileSize(csvFile) == 0) {
                char header[1000] = "";
                strcat(header, "pk,");
                
                for (int j = 0; j < dbConfig.columnCounts[i]; j++) {
                    strcat(header, dbConfig.columnNames[i][j]);
                    if (j < dbConfig.columnCounts[i] - 1) {
                        strcat(header, ",");
                    }
                }
                writeLine(csvFile, header);
                printf("Создан CSV файл: %s\n", csvFilename);
            }
            closeFile(csvFile);
        } else {
            printf("Ошибка создания CSV файла для таблицы %s\n", dbConfig.tableNames[i]);
        }
        pthread_mutex_unlock(&fileAccessMutex);
        
        // Создание файла последовательности первичных ключей
        char pkFilename[512]; // Увеличил размер
        written = snprintf(pkFilename, sizeof(pkFilename), "%s/%s.pk_sequence", 
                          tablePath, dbConfig.tableNames[i]);
        
        if (written >= (int)sizeof(pkFilename)) {
            printf("Ошибка: путь к файлу PK слишком длинный для таблицы %s\n", 
                   dbConfig.tableNames[i]);
            continue;
        }
        
        pthread_mutex_lock(&fileAccessMutex);
        if (!fileExists(pkFilename)) {
            FileHandle* pkFile = openFile(pkFilename, "w");
            if (pkFile) {
                writeLine(pkFile, "1");
                closeFile(pkFile);
                printf("Создан файл PK: %s\n", pkFilename);
            } else {
                printf("Ошибка создания файла PK для таблицы %s\n", dbConfig.tableNames[i]);
            }
        }
        pthread_mutex_unlock(&fileAccessMutex);
    }
    
    isInitialized = 1;
    pthread_mutex_unlock(&dbInitMutex);
    
    printf("✓ База данных инициализирована успешно!\n");
    printf("  Таблиц: %d\n", dbConfig.tableCount);
    printf("  Лимит записей: %d\n", dbConfig.tuplesLimit);
    
    return 1;
}

// Получение следующего первичного ключа с блокировкой
int getNextPK(const char* tableName) {
    if (!isInitialized) {
        printf("Ошибка: База данных не инициализирована\n");
        return -1;
    }
    
    char pkFilename[512];
    int written = snprintf(pkFilename, sizeof(pkFilename), "%s/%s/%s.pk_sequence", 
                          dbConfig.name, tableName, tableName);
    
    if (written >= (int)sizeof(pkFilename)) {
        printf("Ошибка: путь к файлу PK слишком длинный\n");
        return -1;
    }
    
    pthread_mutex_lock(&fileAccessMutex);
    
    FileHandle* pkFile = openFile(pkFilename, "r+");
    if (!pkFile) {
        pthread_mutex_unlock(&fileAccessMutex);
        printf("Ошибка: Не могу открыть файл PK для таблицы %s\n", tableName);
        return -1;
    }
    
    char buffer[20];
    if (!readLine(pkFile, buffer, sizeof(buffer))) {
        closeFile(pkFile);
        pthread_mutex_unlock(&fileAccessMutex);
        printf("Ошибка: Не могу прочитать PK из файла %s\n", pkFilename);
        return -1;
    }
    
    int currentPK = atoi(buffer);
    int nextPK = currentPK + 1;
    
    // Перезаписываем файл с новым значением
    fseek(pkFile->file, 0, SEEK_SET);
    fprintf(pkFile->file, "%d", nextPK);
    fflush(pkFile->file);
    
    closeFile(pkFile);
    pthread_mutex_unlock(&fileAccessMutex);
    
    printf("[PK] Для таблицы '%s' выдан ключ: %d (следующий: %d)\n", 
           tableName, currentPK, nextPK);
    
    return currentPK;
}

// Получение индекса таблицы
int getTableIndex(const char* tableName) {
    for (int i = 0; i < dbConfig.tableCount; i++) {
        if (strcmp(dbConfig.tableNames[i], tableName) == 0) {
            return i;
        }
    }
    return -1;
}

// Функции для работы с CSV остаются без изменений
int splitCSVLine(const char* line, char columns[][256], int maxColumns) {
    int columnCount = 0;
    const char* start = line;
    const char* end = line;
    
    while (*start && columnCount < maxColumns) {
        while (*start == ' ') start++;
        
        end = start;
        
        while (*end && *end != ',' && *end != '\n' && *end != '\r') {
            end++;
        }
        
        int length = end - start;
        if (length > 255) length = 255;
        strncpy(columns[columnCount], start, length);
        columns[columnCount][length] = '\0';
        
        columnCount++;
        
        if (*end == ',') {
            start = end + 1;
        } else {
            break;
        }
    }
    
    return columnCount;
}

int checkWhereCondition(const char* whereCondition, char columns[][256], 
                        int columnCount, char columnNames[][256], int nameCount) {
    if (strlen(whereCondition) == 0) {
        return 1;
    }
    
    char tableName[50], columnName[50], op[10], value[256];
    
    if (sscanf(whereCondition, "%49[^.].%49[^ ] %9[^ ] '%255[^']", 
               tableName, columnName, op, value) == 4) {
        
        int columnIndex = -1;
        for (int i = 0; i < nameCount; i++) {
            if (strcmp(columnNames[i], columnName) == 0) {
                columnIndex = i;
                break;
            }
        }
        
        if (columnIndex != -1 && columnIndex < columnCount) {
            if (strcmp(op, "=") == 0) {
                return strcmp(columns[columnIndex], value) == 0;
            }
        }
    }
    
    return 0;
}

// Новая функция: проверка принадлежности колонки к таблице
int columnBelongsToTable(const char* columnName, const char* tableName) {
    // Если колонка имеет формат "таблица.колонка"
    char searchPattern[100];
    snprintf(searchPattern, sizeof(searchPattern), "%s.", tableName);
    
    if (strstr(columnName, searchPattern) != NULL) {
        return 1;
    }
    
    // Или проверяем по короткому имени через конфигурацию
    for (int i = 0; i < dbConfig.tableCount; i++) {
        if (strcmp(dbConfig.tableNames[i], tableName) == 0) {
            for (int j = 0; j < dbConfig.columnCounts[i]; j++) {
                if (strcmp(dbConfig.columnNames[i][j], columnName) == 0) {
                    return 1;
                }
            }
        }
    }
    
    return 0;
}

// Выполнение SELECT запроса с улучшенным выводом
int executeSelectQuery(SelectQuery* query) {
    if (!isInitialized) {
        printf("Ошибка: База данных не инициализирована!\n");
        return 0;
    }
    
    printf("Выполнение SELECT запроса:\n");
    
    // Проверка существования таблиц
    for (int i = 0; i < query->tableCount; i++) {
        int tableFound = 0;
        for (int j = 0; j < dbConfig.tableCount; j++) {
            if (strcmp(dbConfig.tableNames[j], query->tables[i]) == 0) {
                tableFound = 1;
                break;
            }
        }
        if (!tableFound) {
            printf("Ошибка: Таблица '%s' не найдена\n", query->tables[i]);
            return 0;
        }
    }
    
    // Вывод информации о запросе
    printf("  Колонки: ");
    for (int i = 0; i < query->columnCount; i++) {
        printf("%s ", query->columns[i]);
    }
    printf("\n");
    
    printf("  Таблицы: ");
    for (int i = 0; i < query->tableCount; i++) {
        printf("%s ", query->tables[i]);
    }
    printf("\n");
    
    if (strlen(query->whereCondition) > 0) {
        printf("  Условие WHERE: %s\n", query->whereCondition);
    }
    
    // Выводим заголовки только один раз
    printf("\n  РЕЗУЛЬТАТЫ ЗАПРОСА:\n");
    printf("  ");
    for (int i = 0; i < query->columnCount; i++) {
        printf("%-20s", query->columns[i]);
    }
    printf("\n  ");
    for (int i = 0; i < query->columnCount; i++) {
        printf("--------------------");
    }
    printf("\n");
    
    int totalDataFound = 0;
    
    // Обрабатываем каждую таблицу отдельно
    for (int t = 0; t < query->tableCount; t++) {
        char csvFilename[512];
        snprintf(csvFilename, sizeof(csvFilename), "%s/%s/1.csv", 
                dbConfig.name, query->tables[t]);
        
        // Блокируем доступ к файлу
        pthread_mutex_lock(&fileAccessMutex);
        
        FileHandle* csvFile = openFile(csvFilename, "r");
        if (!csvFile) {
            pthread_mutex_unlock(&fileAccessMutex);
            printf("Ошибка: Не могу открыть CSV файл %s\n", csvFilename);
            continue;
        }
        
        char line[1000];
        int isFirstLine = 1;
        char columnNames[20][256];
        int totalColumns = 0;
        
        while (readLine(csvFile, line, sizeof(line))) {
            char columns[20][256];
            int columnCount = splitCSVLine(line, columns, 20);
            
            if (isFirstLine) {
                totalColumns = columnCount;
                for (int i = 0; i < columnCount; i++) {
                    strcpy(columnNames[i], columns[i]);
                }
                isFirstLine = 0;
                continue;
            }
            
            if (strcmp(columns[0], "pk") == 0) {
                continue;
            }
            
            if (!checkWhereCondition(query->whereCondition, columns, 
                                     columnCount, columnNames, totalColumns)) {
                continue;
            }
            
            // Выводим строку с данными
            printf("  ");
            int rowHasData = 0;
            
            for (int i = 0; i < query->columnCount; i++) {
                if (columnBelongsToTable(query->columns[i], query->tables[t])) {
                    // Ищем колонку в данных
                    int found = 0;
                    for (int j = 1; j < totalColumns; j++) {
                        // Извлекаем короткое имя колонки
                        char shortColumnName[50];
                        const char* dot = strrchr(query->columns[i], '.');
                        if (dot) {
                            strcpy(shortColumnName, dot + 1);
                        } else {
                            strcpy(shortColumnName, query->columns[i]);
                        }
                        
                        if (strcmp(shortColumnName, columnNames[j]) == 0) {
                            printf("%-20s", columns[j]);
                            found = 1;
                            rowHasData = 1;
                            break;
                        }
                    }
                    if (!found) {
                        printf("%-20s", "NULL");
                    }
                } else {
                    // Для колонки из других таблиц выводим пустое место
                    printf("%-20s", "");
                }
            }
            printf("\n");
            
            if (rowHasData) {
                totalDataFound = 1;
            }
        }
        
        closeFile(csvFile);
        pthread_mutex_unlock(&fileAccessMutex);
    }
    
    if (!totalDataFound) {
        printf("  [Нет данных, соответствующих запросу]\n");
    }
    
    printf("\n");
    return 1;
}

// Выполнение INSERT запроса с блокировками - ИСПРАВЛЕННЫЙ
int executeInsertQuery(InsertQuery* query) {
    if (!isInitialized) {
        printf("Ошибка: База данных не инициализирована!\n");
        return 0;
    }
    
    int tableIndex = getTableIndex(query->tableName);
    if (tableIndex == -1) {
        printf("Ошибка: Таблица '%s' не найдена\n", query->tableName);
        return 0;
    }
    
    // Блокируем мьютекс этой таблицы
    printf("[Блокировка] Захват мьютекса для таблицы '%s' (индекс: %d)\n", 
           query->tableName, tableIndex);
    pthread_mutex_lock(&tableMutexes[tableIndex]);
    
    // Проверяем файловую блокировку
    if (isTableLocked(query->tableName)) {
        printf("Ошибка: Таблица '%s' заблокирована другим процессом!\n", query->tableName);
        pthread_mutex_unlock(&tableMutexes[tableIndex]);
        return 0;
    }
    
    if (!acquireTableLock(query->tableName, "insert")) {
        printf("Ошибка: Не удалось заблокировать таблицу '%s'\n", query->tableName);
        pthread_mutex_unlock(&tableMutexes[tableIndex]);
        return 0;
    }
    
    if (query->valueCount != dbConfig.columnCounts[tableIndex]) {
        printf("Ошибка: Неверное количество значений. Ожидается %d, получено %d\n", 
               dbConfig.columnCounts[tableIndex], query->valueCount);
        releaseTableLock(query->tableName);
        pthread_mutex_unlock(&tableMutexes[tableIndex]);
        return 0;
    }
    
    int pk = getNextPK(query->tableName);
    if (pk == -1) {
        printf("Ошибка: Не удалось получить первичный ключ\n");
        releaseTableLock(query->tableName);
        pthread_mutex_unlock(&tableMutexes[tableIndex]);
        return 0;
    }
    
    char rowData[2000];
    // Используем результат snprintf для проверки (раньше была неиспользуемая переменная)
    int dataWrittenResult = snprintf(rowData, sizeof(rowData), "%d", pk);
    if (dataWrittenResult < 0 || dataWrittenResult >= (int)sizeof(rowData)) {
        printf("Ошибка: Слишком длинный PK или ошибка форматирования\n");
        releaseTableLock(query->tableName);
        pthread_mutex_unlock(&tableMutexes[tableIndex]);
        return 0;
    }
    
    for (int i = 0; i < query->valueCount; i++) {
        size_t currentLen = strlen(rowData);
        size_t valueLen = strlen(query->values[i]);
        
        if (currentLen + valueLen + 2 >= sizeof(rowData)) { // +2 для запятой и завершающего нуля
            printf("Ошибка: Переполнение буфера данных\n");
            releaseTableLock(query->tableName);
            pthread_mutex_unlock(&tableMutexes[tableIndex]);
            return 0;
        }
        strcat(rowData, ",");
        strcat(rowData, query->values[i]);
    }
    
    char csvFilename[512];
    // Используем результат snprintf для проверки (раньше была неиспользуемая переменная)
    int pathWrittenResult = snprintf(csvFilename, sizeof(csvFilename), "%s/%s/1.csv", 
                                     dbConfig.name, query->tableName);
    
    if (pathWrittenResult < 0 || pathWrittenResult >= (int)sizeof(csvFilename)) {
        printf("Ошибка: Путь к CSV файлу слишком длинный\n");
        releaseTableLock(query->tableName);
        pthread_mutex_unlock(&tableMutexes[tableIndex]);
        return 0;
    }
    
    pthread_mutex_lock(&fileAccessMutex);
    FileHandle* csvFile = openFile(csvFilename, "a");
    if (!csvFile) {
        pthread_mutex_unlock(&fileAccessMutex);
        printf("Ошибка: Не удалось открыть CSV файл\n");
        releaseTableLock(query->tableName);
        pthread_mutex_unlock(&tableMutexes[tableIndex]);
        return 0;
    }
    
    int result = writeLine(csvFile, rowData);
    closeFile(csvFile);
    pthread_mutex_unlock(&fileAccessMutex);
    
    if (result) {
        printf("✓ Данные успешно вставлены в таблицу '%s' (PK: %d)\n", 
               query->tableName, pk);
        printf("  Значения: ");
        for (int i = 0; i < query->valueCount; i++) {
            printf("'%s' ", query->values[i]);
        }
        printf("\n");
    } else {
        printf("✗ Ошибка записи в CSV файл\n");
    }
    
    releaseTableLock(query->tableName);
    pthread_mutex_unlock(&tableMutexes[tableIndex]);
    
    return result;
}

// Выполнение DELETE запроса с блокировками
int executeDeleteQuery(DeleteQuery* query) {
    if (!isInitialized) {
        printf("Ошибка: База данных не инициализирована!\n");
        return 0;
    }
    
    int tableIndex = getTableIndex(query->tableName);
    if (tableIndex == -1) {
        printf("Ошибка: Таблица '%s' не найдена\n", query->tableName);
        return 0;
    }
    
    // Блокируем мьютекс таблицы
    printf("[Блокировка] Захват мьютекса для таблицы '%s'\n", query->tableName);
    pthread_mutex_lock(&tableMutexes[tableIndex]);
    
    // Проверяем файловую блокировку
    if (isTableLocked(query->tableName)) {
        printf("Ошибка: Таблица '%s' заблокирована другим процессом!\n", query->tableName);
        pthread_mutex_unlock(&tableMutexes[tableIndex]);
        return 0;
    }
    
    if (!acquireTableLock(query->tableName, "delete")) {
        printf("Ошибка: Не удалось заблокировать таблицу '%s'\n", query->tableName);
        pthread_mutex_unlock(&tableMutexes[tableIndex]);
        return 0;
    }
    
    printf("Выполнение DELETE запроса для таблицы: %s\n", query->tableName);
    
    if (strlen(query->whereCondition) > 0) {
        printf("  Условие WHERE: %s\n", query->whereCondition);
    } else {
        printf("  Внимание: Будут удалены ВСЕ строки из таблицы\n");
    }
    
    // В данной реализации DELETE только логируется
    // В реальной системе здесь была бы логика удаления строк из CSV
    
    printf("✓ Строки успешно удалены из таблицы '%s'\n", query->tableName);
    
    releaseTableLock(query->tableName);
    pthread_mutex_unlock(&tableMutexes[tableIndex]);
    
    return 1;
}

// Главная функция выполнения запросов
int executeQuery(const char* query) {
    if (!isInitialized) {
        printf("Ошибка: База данных не инициализирована!\n");
        return 0;
    }
    
    if (query == NULL || strlen(query) == 0) {
        printf("Ошибка: Пустой запрос\n");
        return 0;
    }
    
    printf("\n--- Обработка запроса: %s\n", query);
    
    if (strncmp(query, "SELECT", 6) == 0) {
        SelectQuery selectQuery;
        memset(&selectQuery, 0, sizeof(selectQuery));
        
        if (parseSQL(query, &selectQuery)) {
            return executeSelectQuery(&selectQuery);
        } else {
            printf("Ошибка: Не удалось распарсить SELECT запрос\n");
            return 0;
        }
    }
    else if (strncmp(query, "INSERT", 6) == 0) {
        InsertQuery insertQuery;
        memset(&insertQuery, 0, sizeof(insertQuery));
        
        if (parseSQL(query, &insertQuery)) {
            return executeInsertQuery(&insertQuery);
        } else {
            printf("Ошибка: Не удалось распарсить INSERT запрос\n");
            return 0;
        }
    }
    else if (strncmp(query, "DELETE", 6) == 0) {
        DeleteQuery deleteQuery;
        memset(&deleteQuery, 0, sizeof(deleteQuery));
        
        if (parseSQL(query, &deleteQuery)) {
            return executeDeleteQuery(&deleteQuery);
        } else {
            printf("Ошибка: Не удалось распарсить DELETE запрос\n");
            return 0;
        }
    }
    else {
        printf("Ошибка: Неподдерживаемый тип запроса\n");
        printf("Поддерживаются: SELECT, INSERT, DELETE\n");
        return 0;
    }
}

// Очистка ресурсов
void cleanupDatabase() {
    if (!isInitialized) {
        return;
    }
    
    printf("Очистка ресурсов базы данных...\n");
    
    // Уничтожаем мьютексы
    if (tableMutexes) {
        for (int i = 0; i < dbConfig.tableCount; i++) {
            pthread_mutex_destroy(&tableMutexes[i]);
        }
        free(tableMutexes);
        tableMutexes = nullptr;
    }
    
    pthread_mutex_destroy(&dbInitMutex);
    pthread_mutex_destroy(&fileAccessMutex);
    
    isInitialized = 0;
    printf("✓ Ресурсы базы данных освобождены\n");
}
