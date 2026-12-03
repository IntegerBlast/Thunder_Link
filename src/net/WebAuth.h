/*
 * Acces a la page : code affiche a l'ecran de l'interrupteur -> jeton de
 * session. Sans dependance reseau.
 */

#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>

class WebAuth
{
public:
    static constexpr size_t  CODE_LEN = 12, TOKEN_LEN = 16;
    static constexpr int     MAX_FAILS = 5;
    static constexpr int64_t LOCK_US   = 30000000;

    enum Result { OK, WRONG, LOCKED };

    void begin(const char* code, const char* token)
    {
        copy(this->code, code, sizeof(this->code));
        copy(this->token, token, sizeof(this->token));
        fails  = 0;
        lockUS = 0;
    }

    // Corps : "code=XXXXXXXXXXXX". Casse indifferente.
    Result login(const char* body, size_t n, int64_t nowUS)
    {
        if (lockUS && nowUS < lockUS)
        {
            return LOCKED;
        }
        lockUS = 0;
        char t[CODE_LEN + 1] = {};
        bool shape = n == 5 + CODE_LEN && !memcmp(body, "code=", 5);
        for (size_t i = 0; shape && i < CODE_LEN; i++)
        {
            char c = body[5 + i];
            t[i] = (c >= 'a' && c <= 'z') ? (char) (c - 32) : c;
        }
        if (shape && strlen(code) == CODE_LEN && equal(t, code, CODE_LEN))
        {
            fails = 0;
            return OK;
        }
        if (++fails >= MAX_FAILS)
        {
            fails  = 0;
            lockUS = nowUS + LOCK_US;
        }
        return WRONG;
    }

    bool allowed(const char* t) const
    {
        return strlen(token) == TOKEN_LEN && strlen(t) == TOKEN_LEN && equal(t, token, TOKEN_LEN);
    }
    const char* sessionToken() const { return token; }

private:
    static void copy(char* d, const char* s, size_t n)
    {
        strncpy(d, s, n - 1);
        d[n - 1] = 0;
    }
    // Duree independante de la position de la premiere difference.
    static bool equal(const char* a, const char* b, size_t n)
    {
        uint8_t d = 0;
        for (size_t i = 0; i < n; i++)
        {
            d |= (uint8_t) (a[i] ^ b[i]);
        }
        return d == 0;
    }

    char code[CODE_LEN + 1] = {}, token[TOKEN_LEN + 1] = {};
    int fails = 0;
    int64_t lockUS = 0;
};
