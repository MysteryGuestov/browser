#pragma once

// 取消 _DLL 定义，强制使用静态运行时（避免 __imp_ 前缀符号）
#ifdef _DLL
#undef _DLL
#endif

// 强制 _CRTIMP 为空，避免 __declspec(dllimport)
#ifdef _CRTIMP
#undef _CRTIMP
#endif
#define _CRTIMP

#ifndef min
#define min(a,b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a,b) (((a) > (b)) ? (a) : (b))
#endif
#ifndef lengthof
#define lengthof(x) (sizeof(x)/sizeof(*x))
#endif
#ifndef MAX
#define MAX max
#endif
#ifndef MIN
#define MIN min
#endif
#ifndef CLAMP
#define CLAMP(x,a,b) (MIN(b,MAX(a,x)))
#endif
#ifndef OCM__BASE
#define OCM__BASE (WM_USER+0x1c00)
#endif
#ifndef OCM_COMMAND
#define OCM_COMMAND (OCM__BASE + WM_COMMAND)
#endif
#ifndef OCM_CTLCOLOREDIT
#define OCM_CTLCOLOREDIT (OCM__BASE + WM_CTLCOLOREDIT)
#endif
#ifndef OCM_CTLCOLORSTATIC
#define OCM_CTLCOLORSTATIC (OCM__BASE + WM_CTLCOLORSTATIC)
#endif
