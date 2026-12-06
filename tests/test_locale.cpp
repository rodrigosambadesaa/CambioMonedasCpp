#include "progvoraz_locale.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

int main(void)
{
    assert(progvoraz_locale_set_from_code("English"));
    assert(progvoraz_lang_is_english());
    assert(strcmp(progvoraz_lang_code(), "en") == 0);
    assert(strcmp(progvoraz_tr("hola", "hello"), "hello") == 0);
    assert(!progvoraz_locale_set_from_code("unknown"));
    assert(progvoraz_lang_is_english());
    assert(progvoraz_locale_set_from_code("espanol"));
    assert(progvoraz_locale_set_from_code("español"));
    assert(strcmp(progvoraz_tr("hola", "hello"), "hola") == 0);

    const char *aliases[][2] = {{"EUR", "euro"},
                                {"euros", "euro"},
                                {"US dollar", "dolar"},
                                {"dolares", "dolar"},
                                {"dólares", "dolar"},
                                {"dólar", "dolar"},
                                {"Japanese yen", "yen"},
                                {"yenes", "yen"},
                                {"British pound", "libra"},
                                {"libras", "libra"},
                                {"Swiss franc", "franco_suizo"},
                                {"Canadian dollar", "dolar_canadiense"},
                                {"Australian dollar", "dolar_australiano"},
                                {"Chinese yuan", "yuan_chino"},
                                {"Mexican peso", "peso_mexicano"},
                                {"custom currency", "custom_currency"}};
    for (size_t i = 0; i < sizeof(aliases) / sizeof(aliases[0]); ++i)
    {
        const char *const *alias = aliases[i];
        const char *actual = progvoraz_map_currency_key(alias[0]);
        if (!actual || strcmp(actual, alias[1]) != 0)
        {
            fprintf(stderr, "Alias %s: expected %s, received %s\n", alias[0], alias[1],
                         actual ? actual : "(null)");
            return 1;
        }
    }
    assert(progvoraz_map_currency_key(NULL) == NULL);
    assert(progvoraz_map_currency_key("") == NULL);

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
    assert(progvoraz_cmd_is_add("add") && progvoraz_cmd_is_add("añadir"));
    assert(progvoraz_cmd_is_remove("quitar"));
    assert(progvoraz_cmd_is_calculate("calculate"));
    assert(progvoraz_cmd_is_register("register"));
    assert(progvoraz_cmd_is_specific("especifico") && progvoraz_cmd_is_specific("específico"));
    assert(progvoraz_cmd_is_traditional("traditional"));
    assert(progvoraz_cmd_is_limit("limite") && progvoraz_cmd_is_limit("límite"));
    assert(!progvoraz_cmd_is_exit(NULL));
    assert(!progvoraz_cmd_is_exit("exit-now"));
    puts("Locale alias contract passed.");
    return 0;
}
