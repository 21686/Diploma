# Database Schema — ERD

```mermaid
erDiagram
    %% ═══ CORE / AUTH ═══
    Departments {
        SERIAL     department_id PK
        VARCHAR    name
        TEXT       description
        INT        head_id       FK
        TIMESTAMP  created_at
        TIMESTAMP  updated_at
    }
    Employees {
        SERIAL   employee_id    PK
        VARCHAR  full_name
        VARCHAR  email          UK
        VARCHAR  position
        TEXT     password_hash
        JSONB    accessible_folders
        VARCHAR  status
        TIMESTAMP created_at
    }
    sessions {
        BIGSERIAL session_id   PK
        BIGINT    employee_id  FK
        VARCHAR   token        UK
        BIGINT    expires_at
        BIGINT    created_at
    }
    EmployeeDepartments {
        INT       employee_id   FK
        INT       department_id FK
        TIMESTAMP assigned_at
    }

    %% ═══ MESSENGER ═══
    Chats {
        SERIAL    chat_id    PK
        VARCHAR   name
        TIMESTAMP created_at
    }
    ChatParticipants {
        INT       chat_id     FK
        INT       employee_id FK
        TIMESTAMP joined_at
    }
    Messages {
        BIGSERIAL message_id         PK
        INT       chat_id            FK
        INT       sender_id          FK
        TIMESTAMP sent_at
        TEXT      text_content
        VARCHAR   attached_file_path
    }

    %% ═══ MAIL ═══
    MailFolders {
        BIGSERIAL folder_id   PK
        INT       user_id     FK
        VARCHAR   name
        BOOLEAN   is_system
        TIMESTAMP created_at
    }
    Mails {
        BIGSERIAL mail_id        PK
        INT       sender_id
        VARCHAR   sender_email
        VARCHAR   sender_name
        INT       receiver_id
        VARCHAR   receiver_email
        VARCHAR   subject
        TEXT      body
        VARCHAR   attached_file
        BIGINT    folder_id      FK
        BIGINT    sent_at
        BOOLEAN   is_read
    }

    %% ═══ FILE MANAGER ═══
    Admins {
        SERIAL  admin_id      PK
        VARCHAR full_name
        VARCHAR email         UK
        TEXT    password_hash
        TIMESTAMP created_at
    }
    AdminSessions {
        BIGSERIAL session_id PK
        INT       admin_id   FK
        VARCHAR   token      UK
        TIMESTAMP created_at
        TIMESTAMP expires_at
    }
    FileServerFolders {
        BIGSERIAL folder_id            PK
        BIGINT    parent_id            FK
        VARCHAR   name
        VARCHAR   fs_path
        BOOLEAN   is_shared
        JSONB     allowed_employee_ids
        TIMESTAMP created_at
    }
    FileServerFiles {
        BIGSERIAL file_id     PK
        BIGINT    folder_id   FK
        VARCHAR   name
        VARCHAR   fs_path
        BIGINT    size_bytes
        INT       uploaded_by FK
        BIGINT    uploaded_at
    }
    FileServerAuditLog {
        BIGSERIAL log_id      PK
        INT       employee_id FK
        VARCHAR   action
        BIGINT    file_id
        BIGINT    folder_id
        VARCHAR   file_name
        BIGINT    logged_at
    }
    AdminAuditLog {
        BIGSERIAL log_id    PK
        INT       admin_id  FK
        VARCHAR   action
        BIGINT    folder_id
        TEXT      details
        BIGINT    logged_at
    }

    %% ═══ BOARD ═══
    Boards {
        BIGSERIAL board_id   PK
        VARCHAR   name
        JSONB     member_ids
        JSONB     admin_ids
        BIGINT    created_at
    }
    BoardColumns {
        BIGSERIAL column_id PK
        BIGINT    board_id  FK
        VARCHAR   name
        INT       position
    }
    BoardCards {
        BIGSERIAL card_id     PK
        BIGINT    column_id   FK
        BIGINT    board_id    FK
        VARCHAR   title
        TEXT      description
        VARCHAR   priority
        BIGINT    deadline
        INT       assignee_id FK
        INT       creator_id  FK
        INT       position
        BIGINT    created_at
    }
    BoardAuditLog {
        BIGSERIAL log_id      PK
        BIGINT    board_id    FK
        INT       employee_id FK
        VARCHAR   action
        VARCHAR   entity_type
        BIGINT    entity_id
        TEXT      details
        BIGINT    logged_at
    }

    %% ═══ CALENDAR ═══
    EventCalendar {
        BIGSERIAL event_id      PK
        INT       user_id       FK
        VARCHAR   title
        BIGINT    event_date
        VARCHAR   event_time
        INT       department_id
        BOOLEAN   is_read
        BIGINT    created_at
    }

    %% ─── Связи: Core ───────────────────────────────────────────
    Employees         ||--o{ EmployeeDepartments : "состоит в"
    Departments       ||--o{ EmployeeDepartments : "включает"
    Employees         }o--o| Departments         : "head_id (руководитель)"
    Employees         ||--o{ sessions            : "имеет сессии"

    %% ─── Связи: Messenger ──────────────────────────────────────
    Chats             ||--o{ ChatParticipants    : "участники"
    Employees         ||--o{ ChatParticipants    : "участвует"
    Chats             ||--o{ Messages            : "содержит"
    Employees         ||--o{ Messages            : "отправляет"

    %% ─── Связи: Mail ───────────────────────────────────────────
    Employees         ||--o{ MailFolders         : "владеет"
    MailFolders       ||--o{ Mails               : "содержит"

    %% ─── Связи: File Manager ───────────────────────────────────
    Admins            ||--o{ AdminSessions       : "имеет сессии"
    Admins            ||--o{ AdminAuditLog       : "действия"
    FileServerFolders ||--o{ FileServerFolders   : "parent_id (вложенность)"
    FileServerFolders ||--o{ FileServerFiles     : "содержит"
    Employees         ||--o{ FileServerFiles     : "загружает"
    Employees         ||--o{ FileServerAuditLog  : "действия"

    %% ─── Связи: Board ──────────────────────────────────────────
    Boards            ||--o{ BoardColumns        : "имеет колонки"
    BoardColumns      ||--o{ BoardCards          : "содержит карточки"
    Boards            ||--o{ BoardCards          : "содержит"
    Employees         |o--o{ BoardCards          : "assignee_id"
    Employees         ||--o{ BoardCards          : "creator_id"
    Boards            ||--o{ BoardAuditLog       : "лог"
    Employees         ||--o{ BoardAuditLog       : "действия"

    %% ─── Связи: Calendar ───────────────────────────────────────
    Employees         ||--o{ EventCalendar       : "создаёт события"
```

## Таблицы по модулям

| Модуль | Таблицы |
|--------|---------|
| **Core / Auth** | `Employees`, `Departments`, `EmployeeDepartments`, `sessions` |
| **Messenger** | `Chats`, `ChatParticipants`, `Messages` |
| **Mail** | `MailFolders`, `Mails` |
| **File Manager** | `Admins`, `AdminSessions`, `FileServerFolders`, `FileServerFiles`, `FileServerAuditLog`, `AdminAuditLog` |
| **Board** | `Boards`, `BoardColumns`, `BoardCards`, `BoardAuditLog` |
| **Calendar** | `EventCalendar` |

## Ключевые особенности

- `Employees` — центральная таблица, на неё ссылаются почти все модули
- `Boards.member_ids` / `admin_ids` — JSONB массивы (не FK), связь с `Employees` только логическая
- `Mails.sender_id` / `receiver_id` — не FK (допускают `0` для внешних адресов)
- `FileServerFolders` — самореферентная (дерево папок через `parent_id`)
- `EventCalendar.department_id = 0` — личное событие; `> 0` — для отдела
