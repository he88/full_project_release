#ifndef CHECK_H
#define CHECK_H

#include "log.h"    // 根据你项目中 LOG_I 的定义来包含

/**
 * @brief   执行 expr，并在非 0 时打印失败信息并从当前函数返回 0
 * @note    只能用在返回 int 的函数里；如果你想返回错误码，可以参考下方的 CHECK_RET 宏
 */
#define CHECK(expr)                                                     \
    do {                                                                 \
        int _rc = (expr);                                                \
        if (_rc != 0) {                                                  \
            LOG_I("%s failed! code=%d [%s:%d]\r\n",                      \
                  #expr, _rc, __FILE__, __LINE__);                       \
            return 0;                                                    \
        }                                                                \
    } while (0)

/**
 * @brief   执行 expr，并在非 0 时打印失败信息并从当前函数返回 expr 本身的返回码
 */
#define CHECK_RET(expr)                                                 \
    do {                                                                 \
        int _rc = (expr);                                                \
        if (_rc != 0) {                                                  \
            LOG_I("%s failed! code=%d [%s:%d]\r\n",                      \
                  #expr, _rc, __FILE__, __LINE__);                       \
            return _rc;                                                  \
        }                                                                \
    } while (0)

#endif /* CHECK_H */
