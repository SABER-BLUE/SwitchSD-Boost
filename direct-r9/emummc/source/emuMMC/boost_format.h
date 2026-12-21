// SPDX-License-Identifier: GPL-2.0-only
#pragma once
// Fixed lengths so Ultrahand can update bytes in place. Shared by both stages.
#define BOOST_CFG "[boost]\nmax=104\nwin=08\nkeep=1\nlimit=3\ncmd=0\nlab=1\n"
#define BOOST_LOG "[guard]\ntries=0\nticket=00000000\n"
#define BOOST_ACK "[DDR]\nack=1\nticket="
enum { MAX_AT=12, WIN_AT=20, KEEP_AT=28, LIMIT_AT=36, CMD_AT=42, LAB_AT=48,
       TRIES_AT=14, TICKET_AT=23 };
static int boost_format(const char *b,int journal)
{
    const char *ref=journal?BOOST_LOG:BOOST_CFG;
    unsigned len=journal?sizeof(BOOST_LOG)-1:sizeof(BOOST_CFG)-1;
    for (unsigned i=0;i<512;i++) {
        if (journal && (i==TRIES_AT || (i>=TICKET_AT && i<TICKET_AT+8))) {
            if (b[i]<'0'||b[i]>'9') return 0;
        } else if (!journal && ((i>=MAX_AT && i<MAX_AT+3) || i==WIN_AT || i==WIN_AT+1 ||
                    i==KEEP_AT || i==LIMIT_AT || i==CMD_AT || i==LAB_AT)) continue;
        else if (b[i]!=(i<len?ref[i]:i==511?'\n':' ')) return 0;
    }
    if (journal) return 1;
    return (!memcmp(b+MAX_AT,"104",3)||!memcmp(b+MAX_AT,"166",3)||!memcmp(b+MAX_AT,"200",3)) &&
        (!memcmp(b+WIN_AT,"08",2)||!memcmp(b+WIN_AT,"12",2)||!memcmp(b+WIN_AT,"16",2)) &&
        (b[KEEP_AT]=='0'||b[KEEP_AT]=='1') && b[LIMIT_AT]>='1' && b[LIMIT_AT]<='9' &&
        ((b[CMD_AT]>='0' && b[CMD_AT]<='9') || (b[CMD_AT]>='A' && b[CMD_AT]<='G')) && (b[LAB_AT]=='0'||b[LAB_AT]=='1');
}
