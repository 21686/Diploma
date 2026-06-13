# SQL-миграции Pulse

Файлы из этого каталога применяются механизмом обновления (`update.sh`)
к **работающей** базе данных, без её пересоздания и без потери данных.

## Правила

1. Имя файла — с числовым префиксом для порядка применения:
   `0001_add_card_tags.sql`, `0002_board_archive_flag.sql`, …
2. Каждая миграция **идемпотентна** — повторный запуск не ломается
   и ничего не дублирует. Используйте:
   - `ALTER TABLE ... ADD COLUMN IF NOT EXISTS ...`
   - `CREATE TABLE IF NOT EXISTS ...`
   - `CREATE INDEX IF NOT EXISTS ...`
   - `DROP ... IF EXISTS ...`
   - `INSERT ... ON CONFLICT DO NOTHING`
3. Применяются с `psql -v ON_ERROR_STOP=1` в лексикографическом порядке.
   Любая ошибка прерывает обновление (бинарник к этому моменту ещё не
   перезапущен; перед миграциями `update.sh` делает страховочный `pg_dump`).
4. Никогда не редактируйте уже выпущенную миграцию — добавляйте новую.

## Пример

```sql
-- 0001_add_card_tags.sql
ALTER TABLE BoardCards ADD COLUMN IF NOT EXISTS tags JSONB NOT NULL DEFAULT '[]'::jsonb;
CREATE INDEX IF NOT EXISTS idx_boardcards_tags ON BoardCards USING gin (tags);
```
