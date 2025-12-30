#!/bin/bash

echo "=== ТЕСТ БИРЖИ КРИПТОВАЛЮТ ==="
echo "Этот скрипт тестирует полный сценарий из задания"
echo

# 1. Создаем Alice
echo "1. Создание пользователя Alice..."
ALICE_RESP=$(curl -s -X POST http://localhost:8080/user \
  -H 'Content-Type: application/json' \
  -d '{"username": "alice"}')
echo "Ответ: $ALICE_RESP"

ALICE_KEY=$(echo $ALICE_RESP | sed -n 's/.*"key":"\([^"]*\)".*/\1/p')
echo "Ключ Alice: $ALICE_KEY"
echo

# 2. Создаем Bob
echo "2. Создание пользователя Bob..."
BOB_RESP=$(curl -s -X POST http://localhost:8080/user \
  -H 'Content-Type: application/json' \
  -d '{"username": "bob"}')
echo "Ответ: $BOB_RESP"

BOB_KEY=$(echo $BOB_RESP | sed -n 's/.*"key":"\([^"]*\)".*/\1/p')
echo "Ключ Bob: $BOB_KEY"
echo

# 3. Проверяем лоты
echo "3. Проверка доступных лотов..."
curl -s -X GET http://localhost:8080/lot | python3 -m json.tool 2>/dev/null || curl -s -X GET http://localhost:8080/lot
echo

# 4. Проверяем пары
echo "4. Проверка валютных пар..."
curl -s -X GET http://localhost:8080/pair | python3 -m json.tool 2>/dev/null || curl -s -X GET http://localhost:8080/pair
echo

# 5. Alice покупает 300 RUB за USD (пара RUB/USD - предположим это pair_id=1)
echo "5. Alice покупает 300 RUB за USD по цене 0.015..."
ORDER1_RESP=$(curl -s -X POST http://localhost:8080/order \
  -H 'Content-Type: application/json' \
  -H "X-USER-KEY: $ALICE_KEY" \
  -d '{"pair_id":"1","quantity":"300","price":"0.015","type":"buy"}')
echo "Ответ: $ORDER1_RESP"
echo

# 6. Проверяем баланс Alice после создания ордера
echo "6. Баланс Alice после создания ордера:"
curl -s -X GET http://localhost:8080/balance \
  -H "X-USER-KEY: $ALICE_KEY" | python3 -m json.tool 2>/dev/null || curl -s -X GET http://localhost:8080/balance -H "X-USER-KEY: $ALICE_KEY"
echo

# 7. Проверяем ордера
echo "7. Текущие ордера:"
curl -s -X GET http://localhost:8080/order | python3 -m json.tool 2>/dev/null || curl -s -X GET http://localhost:8080/order
echo

# 8. Bob продает 200 RUB за USD по 0.01
echo "8. Bob продает 200 RUB за USD по цене 0.01..."
ORDER2_RESP=$(curl -s -X POST http://localhost:8080/order \
  -H 'Content-Type: application/json' \
  -H "X-USER-KEY: $BOB_KEY" \
  -d '{"pair_id":"1","quantity":"200","price":"0.01","type":"sell"}')
echo "Ответ: $ORDER2_RESP"
echo

# 9. Проверяем ордера после исполнения
echo "9. Ордера после исполнения:"
curl -s -X GET http://localhost:8080/order | python3 -m json.tool 2>/dev/null || curl -s -X GET http://localhost:8080/order
echo

# 10. Финальные балансы
echo "10. Финальный баланс Alice:"
curl -s -X GET http://localhost:8080/balance \
  -H "X-USER-KEY: $ALICE_KEY" | python3 -m json.tool 2>/dev/null || curl -s -X GET http://localhost:8080/balance -H "X-USER-KEY: $ALICE_KEY"
echo

echo "11. Финальный баланс Bob:"
curl -s -X GET http://localhost:8080/balance \
  -H "X-USER-KEY: $BOB_KEY" | python3 -m json.tool 2>/dev/null || curl -s -X GET http://localhost:8080/balance -H "X-USER-KEY: $BOB_KEY"

echo
echo "=== ТЕСТ ЗАВЕРШЕН ==="
echo
echo "Ожидаемый результат:"
echo "- Alice: +200 RUB, -2 USD, остался ордер на 100 RUB по 0.015"
echo "- Bob: -200 RUB, +2 USD"
echo "- В таблице order должно быть 3 записи (как в примере задания)"
