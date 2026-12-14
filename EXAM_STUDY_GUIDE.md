# INSY 8321 Final Practical Exam — Study & Demo Guide

**File to submit & present:** `27141_InvoiceManagementSystem.c`
**Compile & Run command (PowerShell):**
```powershell
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
gcc -std=c11 -Wall -Wextra -Werror -O2 27141_InvoiceManagementSystem.c -o 27141_InvoiceManagementSystem.exe
.\27141_InvoiceManagementSystem.exe
```

---

## Step-by-Step Practical Exam Walkthrough (Parts a to f)

### Part a) Start-up, Main Menu, Input Validation & Exit
1. **Run the program** (`.\27141_InvoiceManagementSystem.exe`) → shows the banner confirming **10 invoice records loaded automatically** (`IDs 101–110`).
2. **Invalid menu choices**:
   - Type `7` → prints `Invalid input! Number out of range (0 to 6).`
   - Type `abc` → prints `Invalid input! Please enter a valid integer.`
3. **Input validation** (inside Insert `1 -> 1`):
   - Out-of-range ID (e.g. `0` or `99999`) → `Invalid input! Number out of range (1 to 9999).`
   - Empty text field (just press `Enter`) → `Invalid input! Field cannot be empty.`
   - Negative amount (e.g. `-50`) → `Invalid input! Amount cannot be negative or zero.`
4. **Exit**: Enter `0` at the Main Menu → frees all dynamically allocated linked-list nodes and prints `All memory released. Goodbye.`
5. **Code to point to**:
   - `loadInitialInvoices()` (line 178) — loads 10 seeded `InvoiceRecord` entries.
   - `main()` (line 750) — `for (;;)` menu loop + `switch (choice)`.
   - `readNonEmptyString()` (line 97), `readIntInRange()` (line 120), `readPositiveAmount()` (line 147) — `fgets` + `strtol`/`strtod` validation.
   - `releaseAllMemory()` (line 203) — `while (curr != NULL)` loop calling `free(curr)`.

---

### Part b) Array Register (`Menu 1`)
1. **Present structures & constants**:
   - `#define MAX_CAPACITY 20` (line 24)
   - `InvoiceRecord` struct (line 33) & `invoiceRegister[MAX_CAPACITY]` + `registerCount` (lines 76–77).
   - Explain: `registerCount` starts at `0`, increments on insert (`registerCount++`), decrements on delete (`registerCount--`), and never changes on update.
2. **Insert & Duplicate check** (`1 -> 1`):
   - Insert ID `111` → `Invoice ID 111 (INV-1111) added successfully.`
   - Insert ID `111` again → `Duplicate ID 111 rejected!`
3. **Demonstrate Full Array** (Question 3):
   - Change line 24 from `#define MAX_CAPACITY 20` to `#define MAX_CAPACITY 11`, recompile, insert 1 new record (count becomes 11), then try inserting 1 more → `Register is full! (Capacity = 11)`.
   - *(Remember to change `MAX_CAPACITY` back to `20` afterward!)*
4. **Show all records** (`1 -> 2`): displays formatted table + `Total records in register: 11 / 20`.
5. **Update by ID & Missing ID** (`1 -> 3`): try `999` → `not found`; then update `111` → `updated successfully`.
6. **Delete by ID** (`1 -> 4`): delete `111`, then show list (`1 -> 2`) → elements shifted left (`for (int i = idx; i < registerCount - 1; i++)`), **no gap**, total reduced by `1`.

---

### Part c) Singly Linked List (`Menu 2` — Priority Follow-Up Invoices)
1. **Present Node structure**:
   - `struct ListNode` (line 43) and `ListNode *listHead = NULL;` (line 79).
   - **Why `head = NULL` at start?** Because initially there are no nodes in memory; `NULL` marks an empty list and acts as the stopping condition for traversal.
2. **Add at beginning** (`2 -> 1`): enter `101` → `Invoice ID 101 added at the beginning of the list.`
3. **Reject missing register ID & repeated list ID**:
   - Try `999` → `Invoice ID 999 not found in the register.`
   - Try `101` again → `Invoice ID 101 is already in the list.`
4. **Add at end** (`2 -> 2`): enter `105`, then `102`. Point to `createListNodeFromRegister()` (line 413) showing `malloc(sizeof(ListNode))` and `if (node == NULL)` check!
5. **Traverse** (`2 -> 3`): displays every node (`-> NEXT` ... `-> NULL`) and `Total node count: 3`.
6. **Delete head, middle, missing** (`2 -> 4`):
   - Delete `101` (head: updates `listHead = curr->next`) → `removed`
   - Delete `105` (middle: updates `prev->next = curr->next`) → `removed`
   - Try `999` → `not in the list`

---

### Part d) Circular Queue FIFO (`Menu 3` — Payment Processing Desk)
1. **Present structures**:
   - `#define MAX_QUEUE 5` (line 25)
   - `QueueRequest` (line 52) and `CircularQueue` (line 59): `front = 0`, `rear = -1`, `count = 0`.
   - **Explain `% MAX_QUEUE` wrap**: When `rear` or `front` reaches `MAX_QUEUE - 1` (index `4`), `(4 + 1) % 5` wraps back to `0`, reusing freed slots at the start of the array without shifting elements.
2. **ENQUEUE until full** (`3 -> 1`): enqueue 5 IDs (`101`, `102`, `103`, `104`, `105`) → `Token 1 issued...` up to `Token 5`. Try a 6th → `Queue overflow!`.
3. **Show pending requests** (`3 -> 3`): prints `Slot[idx]` from `front` to `rear` in arrival order.
4. **DEQUEUE oldest first** (`3 -> 2`): serves Token 1 first, then Token 2, etc., printing the updated queue each time.
5. **DEQUEUE on empty queue**: after serving all 5, run `3 -> 2` once more → `Queue is empty!`.

---

### Part e) Searching and Sorting (`Menu 4`)
1. **Linear Search** (`4 -> 1`):
   - Search `108` → `Found at position 4 (index 3)`
   - Search `999` → `Invoice ID 999 not found.`
2. **Binary Search** (`4 -> 2`):
   - Automatically calls `sortByIdAscending()` first (`Register sorted by ID ascending.`), then searches `108`.
   - **Explain `low`, `mid`, `high`**: `low` starts at `0`, `high` at `registerCount - 1`, `mid = low + (high - low) / 2`. If `ID[mid] < target`, `low = mid + 1` (discard left half); if `ID[mid] > target`, `high = mid - 1` (discard right half); repeats until found or `low > high`.
3. **Bubble Sort by Amount** (`4 -> 3` Ascending, `4 -> 4` Descending):
   - Shows `BEFORE` and `AFTER` tables; all fields (ID, client, status) move together via **whole-record swap** (`InvoiceRecord temp = invoiceRegister[j]`).
   - Point to `int swapped = 0;` (lines 688, 701): if no swap happens in a full pass, `if (!swapped) break;` exits early in `O(n)` best case.

---

### Part f) Stack: History and Undo (`Menu 5`)
1. **Present structure**:
   - `StackEntry` (`oldRecord` + `operation`) (line 68), `undoStack[MAX_STACK]`, and `int top = -1;` (line 84).
   - Explain `top = -1` means empty stack; `pushUndo()` (line 224) checks `if (top >= MAX_STACK - 1)` for overflow.
2. **Update & Delete push to stack**: point to `pushUndo(invoiceRegister[idx], "UPDATE")` in `updateInvoiceRecord()` (line 349) and `pushUndo(invoiceRegister[idx], "DELETE")` in `deleteInvoiceRecord()` (line 373).
3. **Demo Undo of Update**: view list (`6`), update `101` (`1 -> 3`), undo (`5 -> 2`) → `Undo successful! UPDATE reversed; Invoice ID 101 restored.`, view list (`6`).
4. **Demo Undo of Delete**: delete `102` (`1 -> 4`), undo (`5 -> 2`) → `Undo successful! DELETE reversed; Invoice ID 102 restored.`
5. **Show History & Empty Undo**: show `5 -> 1` (top-to-bottom), then undo until `Nothing to undo.`

---

## 5 Required Flowcharts (Draw These in Your Answer Booklet)

### Flowchart 1 — Part b) Insert into Array Register (with Duplicate & Full Checks)
```mermaid
flowchart TD
    A([Start Insert]) --> B{"registerCount >= MAX_CAPACITY?"}
    B -- Yes --> C["Print 'Register is full!'"] --> Z([End])
    B -- No --> D["Input new Invoice ID"]
    D --> E{"ID already exists in invoiceRegister?"}
    E -- Yes --> F["Print 'Duplicate ID rejected!'"] --> Z
    E -- No --> G["Input Client, Description, Amount, Status"]
    G --> H["invoiceRegister[registerCount] = newRecord\nregisterCount++"]
    H --> I["Print 'Added successfully'"] --> Z
```

### Flowchart 2 — Part c) Delete a Node by Identifier (Singly Linked List)
```mermaid
flowchart TD
    A([Start Delete Node]) --> B{"listHead == NULL?"}
    B -- Yes --> C["Print 'List is empty'"] --> Z([End])
    B -- No --> D["Input target ID\ncurr = listHead, prev = NULL"]
    D --> E{"curr != NULL AND curr->invoiceId != ID?"}
    E -- Yes --> F["prev = curr\ncurr = curr->next"] --> E
    E -- No --> G{"curr == NULL?"}
    G -- Yes --> H["Print 'Not in the list'"] --> Z
    G -- No --> I{"prev == NULL? (Head node)"}
    I -- Yes --> J["listHead = curr->next"] --> L["free(curr)\nPrint 'Removed'"] --> Z
    I -- No --> K["prev->next = curr->next"] --> L
```

### Flowchart 3 — Part d) Circular Queue: ENQUEUE & DEQUEUE
```mermaid
flowchart LR
    subgraph ENQUEUE
        E1([Start ENQUEUE]) --> E2{"count == MAX_QUEUE?"}
        E2 -- Yes --> E3["Print 'Queue overflow'"] --> E6([End])
        E2 -- No --> E4["Input valid Invoice ID & Type"]
        E4 --> E5["rear = (rear + 1) % MAX_QUEUE\nitems[rear] = request\ncount++\nPrint 'Token issued'"] --> E6
    end
    subgraph DEQUEUE
        D1([Start DEQUEUE]) --> D2{"count == 0?"}
        D2 -- Yes --> D3["Print 'Queue is empty'"] --> D6([End])
        D2 -- No --> D4["served = items[front]\nfront = (front + 1) % MAX_QUEUE\ncount--"]
        D4 --> D5["Print served request & queue"] --> D6
    end
```

### Flowchart 4 — Part e) Binary Search (Sorted by ID)
```mermaid
flowchart TD
    A([Start Binary Search]) --> B["Sort invoiceRegister by ID ascending"]
    B --> C["Input target ID\nlow = 0, high = registerCount - 1"]
    C --> D{"low <= high?"}
    D -- No --> E["Print 'Not found'"] --> Z([End])
    D -- Yes --> F["mid = low + (high - low) / 2"]
    F --> G{"invoiceRegister[mid].invoiceId == target?"}
    G -- Yes --> H["Print 'Found at index mid'"] --> Z
    G -- No --> I{"invoiceRegister[mid].invoiceId < target?"}
    I -- Yes --> J["low = mid + 1"] --> D
    I -- No --> K["high = mid - 1"] --> D
```

### Flowchart 5 — Part f) Undo Operation (Stack)
```mermaid
flowchart TD
    A([Start Undo]) --> B{"top == -1?"}
    B -- Yes --> C["Print 'Nothing to undo'"] --> Z([End])
    B -- No --> D["entry = undoStack[top]\ntop--"]
    D --> E{"entry.operation == 'UPDATE'?"}
    E -- Yes --> F["Find entry.oldRecord.invoiceId in register\nOverwrite with entry.oldRecord\nPrint 'Undo successful'"] --> Z
    E -- No --> G{"registerCount < MAX_CAPACITY?"}
    G -- No --> H["Print 'Register is full'"] --> Z
    G -- Yes --> I["invoiceRegister[registerCount++] = entry.oldRecord\nPrint 'Undo successful'"] --> Z
```
