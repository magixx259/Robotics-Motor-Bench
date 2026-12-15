#ifndef HTDW_BOARD_H
#define HTDW_BOARD_H

#include "ht_protocol.h"

void board_init(void);
uint32_t board_ms(void);
bool board_key_down(void);
bool board_can_receive(HtFrame *frame);
bool board_can_send(const HtFrame *frame);
bool board_can_fault(void);
void board_can_cancel(void);
void board_watchdog_feed(void);

#endif
