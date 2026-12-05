#include "progvoraz_locale.h"
#include <cassert>
#include <cstring>
#include <cstdio>

int main()
{
    assert(progvoraz_locale_set_from_code("English"));
    assert(progvoraz_lang_is_english());
    assert(std::strcmp(progvoraz_lang_code(), "en") == 0);
    assert(std::strcmp(progvoraz_tr("hola", "hello"), "hello") == 0);
    assert(!progvoraz_locale_set_from_code("unknown"));
    assert(progvoraz_lang_is_english());
    assert(progvoraz_locale_set_from_code("espanol"));
    assert(std::strcmp(progvoraz_tr("hola", "hello"), "hola") == 0);

    const char *aliases[][2] = {{"EUR", "euro"},
                                {"euros", "euro"},
                                {"US dollar", "dolar"},
                                {"dolares", "dolar"},
                                {"Japanese yen", "yen"},
                                {"yenes", "yen"},
                                {"British pound", "libra"},
                                {"libras", "libra"},
                                {"Swiss franc", "franco_suizo"},
                                {"Canadian dollar", "dolar_canadiense"},
                                {"Australian dollar", "dolar_australiano"},
                                {"Chinese yuan", "yuan_chino"},
                                {"Mexican peso", "peso_mexicano"}};
    for (const auto &alias : aliases)
    {
        const char *actual = progvoraz_map_currency_key(alias[0]);
        if (!actual || std::strcmp(actual, alias[1]) != 0)
        {
            std::fprintf(stderr, "Alias %s: expected %s, received %s\n", alias[0], alias[1],
                         actual ? actual : "(null)");
            return 1;
        }
    }
    assert(progvoraz_map_currency_key(nullptr) == nullptr);
    assert(progvoraz_map_currency_key("") == nullptr);

    assert(progvoraz_cmd_is_exit("QUIT") && progvoraz_cmd_is_exit("salir"));
    assert(progvoraz_cmd_is_back("BACK"));
    assert(progvoraz_cmd_is_mode("modo"));
    assert(progvoraz_cmd_is_history("HISTORY"));
    assert(progvoraz_cmd_is_summary("resumen"));
    assert(progvoraz_cmd_is_snapshot("snapshot"));
    assert(progvoraz_cmd_is_restore("RESTORE"));
    assert(progvoraz_cmd_is_report("reporte"));
    assert(progvoraz_cmd_is_json("JSON"));
    assert(progvoraz_cmd_is_convert("convertir"));
    assert(progvoraz_cmd_is_limited("limited"));
    assert(progvoraz_cmd_is_unlimited("ilimitado"));
    assert(progvoraz_cmd_is_add("add"));
    assert(progvoraz_cmd_is_remove("quitar"));
    assert(progvoraz_cmd_is_calculate("calculate"));
    assert(progvoraz_cmd_is_register("register"));
    assert(progvoraz_cmd_is_specific("especifico"));
    assert(progvoraz_cmd_is_traditional("traditional"));
    assert(progvoraz_cmd_is_limit("limite"));
    assert(!progvoraz_cmd_is_exit(nullptr));
    assert(!progvoraz_cmd_is_exit("exit-now"));
}
