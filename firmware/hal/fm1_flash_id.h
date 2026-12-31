/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* The 1 MiB SPI NOR parts FM-1s are built with, by JEDEC id: Puya (0x85) and, on newer units, UCUN UC25HQ80 (0xB3).
 * Both take the commands of fm1_flash.h (4 KiB erase, page program, fast read). On any other part the firmware keeps
 * its hands off the flash: no saves and no update entry. (The second id: from Tessera, which runs on such units.) */
#pragma once
#define FL_ID_PUYA 0x856014u
#define FL_ID_UCUN 0xB36014u
#define FL_ID_OK(id) ((id) == FL_ID_PUYA || (id) == FL_ID_UCUN)
