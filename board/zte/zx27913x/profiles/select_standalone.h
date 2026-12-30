/* SPDX-License-Identifier: GPL-2.0+ */
/* Standalone (non-DTS-generated) board profile selector */
#ifndef _ZWRT_BOARD_PROFILES_SELECT_STANDALONE_H_
#define _ZWRT_BOARD_PROFILES_SELECT_STANDALONE_H_

#if defined(CONFIG_ZWRT_BOARD_T60G)
#include "t60g.h"
#define _ZWRT_STANDALONE_PROFILE_SELECTED_ 1
#elif defined(CONFIG_ZWRT_BOARD_SR1010)
#include "sr1010.h"
#define _ZWRT_STANDALONE_PROFILE_SELECTED_ 1
#endif

#endif /* _ZWRT_BOARD_PROFILES_SELECT_STANDALONE_H_ */
