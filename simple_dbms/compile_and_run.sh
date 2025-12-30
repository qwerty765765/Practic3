#!/bin/bash

echo "========================================"
echo "      КОМПИЛЯЦИЯ ПРОСТОЙ СУБД           "
echo "  с сетевым интерфейсом и многопоточностью"
echo "========================================"
echo ""

# Создаем необходимые директории
mkdir -p build
mkdir -p data

echo "Проверка зависимостей..."

# Проверяем компилятор
if ! command -v g++ &> /dev/null; then
    echo "✗ ОШИБКА: Компилятор g++ не найден!"
    echo "Установите компилятор:"
    echo "  Ubuntu/Debian: sudo apt install g++"
    echo "  CentOS/RHEL:   sudo yum install gcc-c++"
    echo "  Mac:           xcode-select --install"
    exit 1
fi

echo "✓ Компилятор g++ найден"

# Проверяем операционную систему
OS_TYPE="unknown"
if [[ "$OSTYPE" == "linux-gnu"* ]]; then
    OS_TYPE="linux"
    echo "✓ ОС: Linux"
elif [[ "$OSTYPE" == "darwin"* ]]; then
    OS_TYPE="mac"
    echo "✓ ОС: macOS"
elif [[ "$OSTYPE" == "msys" ]] || [[ "$OSTYPE" == "win32" ]]; then
    OS_TYPE="windows"
    echo "✓ ОС: Windows (MinGW)"
else
    echo "⚠ Предупреждение: Неизвестная ОС: $OSTYPE"
    OS_TYPE="generic"
fi

echo ""
echo "Компиляция исходных файлов..."

# Флаги компиляции
CXXFLAGS="-Wall -Wextra -std=c++11 -g -O2"
LDFLAGS=""

# Платформо-зависимые настройки
case $OS_TYPE in
    "linux" | "mac")
        echo "Используются флаги для Linux/Mac"
        LDFLAGS="-lpthread"
        OUTPUT="build/dbms"
        ;;
    "windows")
        echo "Используются флаги для Windows"
        LDFLAGS="-lws2_32 -lpthread"
        OUTPUT="build/dbms.exe"
        ;;
    *)
        echo "Используются общие флаги"
        LDFLAGS="-lpthread"
        OUTPUT="build/dbms"
        ;;
esac

# Список исходных файлов
SOURCE_FILES=(
    "src/main.cpp"
    "src/database.cpp"
    "src/sql_parser.cpp"
    "src/file_manager.cpp"
    "src/lock_manager.cpp"
    "src/config.cpp"
    "src/network_server.cpp"
    "src/client_handler.cpp"
    "src/exchange.cpp"
    "src/http_server.cpp"
)

# Компилируем
echo ""
echo "Запуск компиляции..."
echo "g++ -o $OUTPUT ${SOURCE_FILES[@]} $CXXFLAGS $LDFLAGS"
echo ""

g++ -o "$OUTPUT" "${SOURCE_FILES[@]}" $CXXFLAGS $LDFLAGS

# Проверяем результат
if [ $? -eq 0 ]; then
    echo ""
    echo "========================================"
    echo "✓ КОМПИЛЯЦИЯ УСПЕШНО ЗАВЕРШЕНА!"
    echo "========================================"
    echo ""
    echo "Исполняемый файл: $OUTPUT"
    echo ""
    
    # Показываем инструкцию
    case $OS_TYPE in
        "linux" | "mac")
            echo "ИНСТРУКЦИЯ ПО ЗАПУСКУ:"
            echo "1. Запустите программу: ./$OUTPUT"
            echo "2. Выберите режим работы:"
            echo "   1 - Консольный режим"
            echo "   2 - Сетевой сервер (порт 7432)"
            echo ""
            echo "ДЛЯ ТЕСТИРОВАНИЯ СЕТЕВОГО РЕЖИМА:"
            echo "1. Запустите сервер (выберите опцию 2)"
            echo "2. В другом терминале подключитесь:"
            echo "   telnet localhost 7432"
            echo "   или"
            echo "   nc localhost 7432"
            echo "3. Отправляйте SQL запросы"
            ;;
        "windows")
            echo "ИНСТРУКЦИЯ ПО ЗАПУСКУ:"
            echo "1. Запустите программу: $OUTPUT"
            echo "2. Выберите режим работы:"
            echo "   1 - Консольный режим"
            echo "   2 - Сетевой сервер (порт 7432)"
            echo ""
            echo "ДЛЯ ТЕСТИРОВАНИЯ СЕТЕВОГО РЕЖИМА:"
            echo "1. Запустите сервер (выберите опцию 2)"
            echo "2. В другом окне командной строки:"
            echo "   telnet 127.0.0.1 7432"
            echo "3. Отправляйте SQL запросы"
            ;;
    esac
    
    echo ""
    echo "БЫСТРЫЙ ТЕСТ КОМПИЛЯЦИИ:"
    echo "Чтобы проверить, что все работает:"
    echo "  ./$OUTPUT"
    echo "  (выберите 1, затем 1 для тестовых запросов)"
    
    # Автоматический запуск теста?
    read -p "Запустить программу сейчас? (y/N): " -n 1 -r
    echo ""
    if [[ $REPLY =~ ^[Yy]$ ]]; then
        echo ""
        echo "========================================"
        echo "  ЗАПУСК ПРОГРАММЫ"
        echo "========================================"
        if [[ $OS_TYPE == "windows" ]]; then
            cmd //c "$OUTPUT"
        else
            ./"$OUTPUT"
        fi
    fi
    
else
    echo ""
    echo "========================================"
    echo "✗ ОШИБКА КОМПИЛЯЦИИ!"
    echo "========================================"
    echo ""
    echo "Возможные причины:"
    echo "1. Отсутствуют необходимые библиотеки"
    echo "2. Ошибка в исходном коде"
    echo "3. Проблемы с правами доступа"
    echo ""
    echo "Попробуйте скомпилировать вручную:"
    echo "g++ -o build/test src/*.cpp -Wall -std=c++11"
    exit 1
fi

echo ""
echo "========================================"
echo "  КОМПИЛЯЦИЯ ЗАВЕРШЕНА"
echo "========================================"
