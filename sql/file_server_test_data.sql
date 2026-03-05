

-- ── Администраторы файлового сервера ────────────────────────────────────────

INSERT INTO Admins (admin_id, full_name, email, password_hash)
VALUES 
    (1, 'Системный администратор', 'admin@pulse.local', 'hash_admin_password'),
    (2, 'Администратор безопасности', 'security@pulse.local', 'hash_security_password')
ON CONFLICT (email) DO NOTHING;

ALTER SEQUENCE IF EXISTS fileserversfolders_folder_id_seq RESTART WITH 1;

INSERT INTO FileServerFolders (folder_id, name, parent_id, fs_path, allowed_employee_ids, is_shared)
VALUES 
    (1, 'Общие документы', NULL, '/shared/company', '[]', TRUE),
    (2, 'Проекты', NULL, '/projects', '[]', TRUE),
    (3, 'Отчёты', NULL, '/reports', '[]', TRUE),
    
    (4, 'Отдел разработки', NULL, '/departments/development', '[2,5]', FALSE),
    (5, 'Отдел дизайна', NULL, '/departments/design', '[3]', FALSE),
    (6, 'Отдел тестирования', NULL, '/departments/qa', '[4]', FALSE),
    
    (7, 'Архив проектов 2024', NULL, '/archive/2024', '[]', TRUE),
    (8, 'Архив проектов 2023', NULL, '/archive/2023', '[]', TRUE);

INSERT INTO FileServerFolders (folder_id, name, parent_id, fs_path, allowed_employee_ids, is_shared)
VALUES 
    (10, 'Политики компании', 1, '/shared/company/policies', '[]', TRUE),
    (11, 'Шаблоны документов', 1, '/shared/company/templates', '[]', TRUE),
    (12, 'Онбординг', 1, '/shared/company/onboarding', '[]', TRUE),
    
    (20, 'Проект "Сайт"', 2, '/projects/website', '[1,2,3]', FALSE),
    (21, 'Проект "Мобильное приложение"', 2, '/projects/mobile-app', '[1,2,4]', FALSE),
    (22, 'Проект "API"', 2, '/projects/api', '[2,5]', FALSE),
    
    (30, 'Ежемесячные отчёты', 3, '/reports/monthly', '[]', TRUE),
    (31, 'Квартальные отчёты', 3, '/reports/quarterly', '[1]', FALSE),
    (32, 'Годовые отчёты', 3, '/reports/yearly', '[1]', FALSE),
    
    (40, 'Документация API', 4, '/departments/development/api-docs', '[2,5]', FALSE),
    (41, 'Исходный код', 4, '/departments/development/source', '[2,5]', FALSE),
    (42, 'Конфигурации', 4, '/departments/development/configs', '[5]', FALSE),
    
    (50, 'Макеты UI', 5, '/departments/design/ui-mockups', '[3]', FALSE),
    (51, 'Брендинг', 5, '/departments/design/branding', '[3]', FALSE),
    (52, 'Иконки и ресурсы', 5, '/departments/design/assets', '[2,3]', FALSE),
    
    (60, 'Тест-кейсы', 6, '/departments/qa/test-cases', '[4]', FALSE),
    (61, 'Отчёты о багах', 6, '/departments/qa/bug-reports', '[2,4]', FALSE),
    (62, 'Автотесты', 6, '/departments/qa/automation', '[4,5]', FALSE),
    
    (70, 'Завершённые проекты Q1', 7, '/archive/2024/q1', '[]', TRUE),
    (71, 'Завершённые проекты Q2', 7, '/archive/2024/q2', '[]', TRUE),
    (72, 'Завершённые проекты Q3', 7, '/archive/2024/q3', '[]', TRUE),
    (73, 'Завершённые проекты Q4', 7, '/archive/2024/q4', '[]', TRUE);

ALTER SEQUENCE IF EXISTS fileserverfiles_file_id_seq RESTART WITH 1;

-- Файлы в корневых папках
INSERT INTO FileServerFiles (file_id, folder_id, name, fs_path, size_bytes, uploaded_by)
VALUES 
    -- Общие документы
    (1, 1, 'Устав компании.pdf', '/shared/company/charter.pdf', 2458624, 1),
    (2, 1, 'Правила внутреннего распорядка.docx', '/shared/company/rules.docx', 156432, 1),
    (3, 1, 'Контакты сотрудников.xlsx', '/shared/company/contacts.xlsx', 89234, 1),
    
    -- Проекты
    (4, 2, 'План проектов 2026.xlsx', '/projects/plan_2026.xlsx', 234567, 1),
    (5, 2, 'Дорожная карта Q1-Q2.pdf', '/projects/roadmap_q1q2.pdf', 1245678, 1),
    
    -- Отчёты
    (6, 3, 'Отчёт за январь 2026.pdf', '/reports/jan_2026.pdf', 567890, 1),
    (7, 3, 'Отчёт за февраль 2026.pdf', '/reports/feb_2026.pdf', 623451, 1),
    
    -- Отдел разработки
    (8, 4, 'README.md', '/departments/development/README.md', 4521, 2),
    (9, 4, 'Coding Standards.pdf', '/departments/development/coding_standards.pdf', 345678, 2),
    
    -- Отдел дизайна
    (10, 5, 'Style Guide 2026.fig', '/departments/design/style_guide.fig', 12456789, 3),
    (11, 5, 'Color Palette.pdf', '/departments/design/colors.pdf', 234567, 3),
    
    -- Отдел тестирования
    (12, 6, 'QA Process.pdf', '/departments/qa/process.pdf', 456789, 4),
    (13, 6, 'Checklist template.xlsx', '/departments/qa/checklist.xlsx', 45678, 4);

-- Файлы во вложенных папках
INSERT INTO FileServerFiles (file_id, folder_id, name, fs_path, size_bytes, uploaded_by)
VALUES 
    -- Политики компании
    (100, 10, 'Политика безопасности.pdf', '/shared/company/policies/security.pdf', 789012, 1),
    (101, 10, 'Политика конфиденциальности.pdf', '/shared/company/policies/privacy.pdf', 567234, 1),
    (102, 10, 'NDA шаблон.docx', '/shared/company/policies/nda.docx', 123456, 1),
    
    -- Шаблоны документов
    (110, 11, 'Шаблон служебной записки.docx', '/shared/company/templates/memo.docx', 34567, 1),
    (111, 11, 'Шаблон приказа.docx', '/shared/company/templates/order.docx', 45678, 1),
    (112, 11, 'Шаблон договора.docx', '/shared/company/templates/contract.docx', 89012, 1),
    
    -- Онбординг
    (120, 12, 'Welcome Pack.pdf', '/shared/company/onboarding/welcome.pdf', 2345678, 1),
    (121, 12, 'Первые шаги новичка.md', '/shared/company/onboarding/first_steps.md', 12345, 1),
    (122, 12, 'Список оборудования.xlsx', '/shared/company/onboarding/equipment.xlsx', 23456, 1),
    
    -- Проект "Сайт"
    (200, 20, 'ТЗ на сайт.docx', '/projects/website/requirements.docx', 234567, 1),
    (201, 20, 'Прототипы главной.fig', '/projects/website/homepage.fig', 5678901, 3),
    (202, 20, 'Дизайн-макет v2.fig', '/projects/website/design_v2.fig', 8901234, 3),
    (203, 20, 'Техническая документация.md', '/projects/website/tech_docs.md', 56789, 2),
    
    -- Проект "Мобильное приложение"
    (210, 21, 'Концепция приложения.pdf', '/projects/mobile-app/concept.pdf', 1234567, 1),
    (211, 21, 'User Flow Diagram.png', '/projects/mobile-app/userflow.png', 456789, 3),
    (212, 21, 'Список фич v1.0.xlsx', '/projects/mobile-app/features.xlsx', 67890, 4),
    (213, 21, 'Тест-план.md', '/projects/mobile-app/test_plan.md', 23456, 4),
    
    -- Проект "API"
    (220, 22, 'API Specification OpenAPI.yaml', '/projects/api/openapi.yaml', 78901, 2),
    (221, 22, 'Authentication Guide.md', '/projects/api/auth_guide.md', 34567, 2),
    (222, 22, 'Rate Limiting Policy.md', '/projects/api/rate_limiting.md', 12345, 5),
    (223, 22, 'Docker Compose для API.yaml', '/projects/api/docker-compose.yaml', 5678, 5),
    
    -- Ежемесячные отчёты
    (300, 30, 'Январь 2026 - Разработка.pdf', '/reports/monthly/jan_dev.pdf', 345678, 2),
    (301, 30, 'Январь 2026 - Дизайн.pdf', '/reports/monthly/jan_design.pdf', 456789, 3),
    (302, 30, 'Февраль 2026 - Разработка.pdf', '/reports/monthly/feb_dev.pdf', 378901, 2),
    (303, 30, 'Февраль 2026 - Тестирование.pdf', '/reports/monthly/feb_qa.pdf', 289012, 4),
    
    -- Квартальные отчёты
    (310, 31, 'Q4 2025 - Итоги.pdf', '/reports/quarterly/q4_2025.pdf', 1234567, 1),
    (311, 31, 'Q1 2026 - План.pdf', '/reports/quarterly/q1_2026_plan.pdf', 567890, 1),
    
    -- Годовые отчёты
    (320, 32, 'Годовой отчёт 2025.pdf', '/reports/yearly/2025.pdf', 5678901, 1),
    (321, 32, 'Презентация для акционеров.pptx', '/reports/yearly/2025_presentation.pptx', 12345678, 1),
    
    -- Документация API
    (400, 40, 'REST API Reference.md', '/departments/development/api-docs/rest.md', 89012, 2),
    (401, 40, 'GraphQL Schema.graphql', '/departments/development/api-docs/graphql.graphql', 45678, 2),
    (402, 40, 'WebSocket Protocol.md', '/departments/development/api-docs/websocket.md', 23456, 5),
    
    -- Исходный код
    (410, 41, 'main.cpp', '/departments/development/source/main.cpp', 12345, 2),
    (411, 41, 'server.cpp', '/departments/development/source/server.cpp', 34567, 2),
    (412, 41, 'database.cpp', '/departments/development/source/database.cpp', 45678, 2),
    (413, 41, 'utils.h', '/departments/development/source/utils.h', 8901, 2),
    
    -- Конфигурации
    (420, 42, 'nginx.conf', '/departments/development/configs/nginx.conf', 3456, 5),
    (421, 42, 'docker-compose.prod.yaml', '/departments/development/configs/docker-compose.prod.yaml', 2345, 5),
    (422, 42, '.env.example', '/departments/development/configs/.env.example', 567, 5),
    
    -- Макеты UI
    (500, 50, 'Dashboard v3.fig', '/departments/design/ui-mockups/dashboard.fig', 9876543, 3),
    (501, 50, 'Settings Page.fig', '/departments/design/ui-mockups/settings.fig', 5432109, 3),
    (502, 50, 'Profile Page.fig', '/departments/design/ui-mockups/profile.fig', 4321098, 3),
    (503, 50, 'Mobile Screens.fig', '/departments/design/ui-mockups/mobile.fig', 8765432, 3),
    
    -- Брендинг
    (510, 51, 'Logo variants.ai', '/departments/design/branding/logo.ai', 3456789, 3),
    (511, 51, 'Brand Guidelines.pdf', '/departments/design/branding/guidelines.pdf', 7654321, 3),
    (512, 51, 'Business Card Template.psd', '/departments/design/branding/card.psd', 2345678, 3),
    
    -- Иконки и ресурсы
    (520, 52, 'Icon Set 2026.zip', '/departments/design/assets/icons.zip', 1234567, 3),
    (521, 52, 'UI Kit.fig', '/departments/design/assets/ui_kit.fig', 6543210, 3),
    (522, 52, 'Illustrations pack.zip', '/departments/design/assets/illustrations.zip', 8765432, 3),
    
    -- Тест-кейсы
    (600, 60, 'Test Cases - Auth.xlsx', '/departments/qa/test-cases/auth.xlsx', 123456, 4),
    (601, 60, 'Test Cases - Profile.xlsx', '/departments/qa/test-cases/profile.xlsx', 98765, 4),
    (602, 60, 'Test Cases - Messenger.xlsx', '/departments/qa/test-cases/messenger.xlsx', 145678, 4),
    (603, 60, 'Regression Suite Q1.xlsx', '/departments/qa/test-cases/regression_q1.xlsx', 234567, 4),
    
    -- Отчёты о багах
    (610, 61, 'Bug Report Template.xlsx', '/departments/qa/bug-reports/template.xlsx', 45678, 4),
    (611, 61, 'Critical Bugs Jan 2026.xlsx', '/departments/qa/bug-reports/critical_jan.xlsx', 67890, 4),
    (612, 61, 'Bug Metrics Q4 2025.pdf', '/departments/qa/bug-reports/metrics_q4.pdf', 234567, 4),
    
    -- Автотесты
    (620, 62, 'pytest.ini', '/departments/qa/automation/pytest.ini', 234, 4),
    (621, 62, 'conftest.py', '/departments/qa/automation/conftest.py', 5678, 4),
    (622, 62, 'test_auth.py', '/departments/qa/automation/test_auth.py', 12345, 4),
    (623, 62, 'test_api.py', '/departments/qa/automation/test_api.py', 23456, 4),
    (624, 62, 'requirements-test.txt', '/departments/qa/automation/requirements.txt', 456, 5),
    
    -- Архив Q1 2024
    (700, 70, 'Project Alpha - Final Report.pdf', '/archive/2024/q1/alpha_final.pdf', 2345678, 1),
    (701, 70, 'Project Beta - Handover.docx', '/archive/2024/q1/beta_handover.docx', 456789, 1),
    
    -- Архив Q2 2024
    (710, 71, 'Project Gamma - Documentation.zip', '/archive/2024/q2/gamma_docs.zip', 12345678, 1),
    (711, 71, 'Project Delta - Source Code.zip', '/archive/2024/q2/delta_source.zip', 45678901, 2),
    
    -- Архив Q3 2024
    (720, 72, 'Project Epsilon - Presentation.pptx', '/archive/2024/q3/epsilon_presentation.pptx', 8901234, 1),
    (721, 72, 'Project Zeta - Analysis.pdf', '/archive/2024/q3/zeta_analysis.pdf', 1234567, 4),
    
    -- Архив Q4 2024
    (730, 73, 'Year End Summary 2024.pdf', '/archive/2024/q4/year_end.pdf', 3456789, 1),
    (731, 73, 'Lessons Learned 2024.docx', '/archive/2024/q4/lessons_learned.docx', 234567, 1);

-- ── Журнал действий (примеры записей) ───────────────────────────────────────

INSERT INTO FileServerAuditLog (employee_id, action, file_id, folder_id, file_name)
VALUES 
    (1, 'upload', 1, 1, 'Устав компании.pdf'),
    (1, 'upload', 2, 1, 'Правила внутреннего распорядка.docx'),
    (2, 'upload', 8, 4, 'README.md'),
    (3, 'upload', 10, 5, 'Style Guide 2026.fig'),
    (4, 'upload', 12, 6, 'QA Process.pdf'),
    (2, 'upload', 200, 20, 'ТЗ на сайт.docx'),
    (3, 'upload', 201, 20, 'Прототипы главной.fig'),
    (5, 'upload', 220, 22, 'API Specification OpenAPI.yaml'),
    (1, 'download', 200, 20, 'ТЗ на сайт.docx'),
    (4, 'download', 220, 22, 'API Specification OpenAPI.yaml');

-- ── Журнал действий администраторов ─────────────────────────────────────────

INSERT INTO AdminAuditLog (admin_id, action, folder_id, details)
VALUES 
    (1, 'create_folder', 1, 'Создана корневая папка "Общие документы"'),
    (1, 'create_folder', 2, 'Создана корневая папка "Проекты"'),
    (1, 'create_folder', 3, 'Создана корневая папка "Отчёты"'),
    (1, 'edit_folder', 4, 'Изменены права доступа для папки "Отдел разработки"'),
    (2, 'create_folder', 7, 'Создан архив проектов 2024'),
    (1, 'delete_folder', 99, 'Удалена тестовая папка');

-- ── Обновление последовательностей ──────────────────────────────────────────

SELECT setval('fileserversfolders_folder_id_seq', (SELECT MAX(folder_id) FROM FileServerFolders));
SELECT setval('fileserverfiles_file_id_seq', (SELECT MAX(file_id) FROM FileServerFiles));

-- ── Проверка данных ─────────────────────────────────────────────────────────

-- Показать статистику
SELECT 
    'FileServerFolders' AS table_name, 
    COUNT(*) AS row_count 
FROM FileServerFolders
UNION ALL
SELECT 
    'FileServerFiles', 
    COUNT(*) 
FROM FileServerFiles
UNION ALL
SELECT 
    'FileServerAuditLog', 
    COUNT(*) 
FROM FileServerAuditLog
UNION ALL
SELECT 
    'AdminAuditLog', 
    COUNT(*) 
FROM AdminAuditLog;
