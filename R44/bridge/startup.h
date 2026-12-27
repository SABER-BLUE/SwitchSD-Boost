// SPDX-License-Identifier: GPL-2.0-only
#pragma once
// Do not treat a permission failure or a silent port as evidence of a missing process.
static int can_launch(unsigned port_rc,unsigned pid_rc,int matching,int tried){
    return port_rc==0xf201 && pid_rc==0x20f && matching && !tried;
}
