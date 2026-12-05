#ifndef _WIN32

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bigint.h"
#include "moneda_gestion.h"
#include "algoritmo_cambio.h"
#include "progvoraz_locale.h"
#include "exchange_api.h"
#include "portable_cli.h"
#include <fstream>
#include <stdexcept>
#include <iostream>
#include <limits>
#include <string>

#define MAX_MONEDAS 64
#define MAX_NOMBRE 64

static int leer_linea(char *buffer, size_t tam)
{
    if (fgets(buffer, (int)tam, stdin) == NULL)
        return 0;

    buffer[strcspn(buffer, "\r\n")] = '\0';
    return 1;
}

static void a_minusculas(char *texto)
{
    size_t i;

    if (texto == NULL)
        return;

    for (i = 0; texto[i] != '\0'; i++)
        texto[i] = (char)tolower((unsigned char)texto[i]);
}

static int es_numero(const char *s)
{
    size_t i;

    if (s == NULL || *s == '\0')
        return 0;

    for (i = 0; s[i] != '\0'; i++)
    {
        if (!isdigit((unsigned char)s[i]))
            return 0;
    }

    return 1;
}

static int cargar_nombres_moneda(char monedas[MAX_MONEDAS][MAX_NOMBRE], int *cantidad)
{
    FILE *fp = fopen("monedas.txt", "r");
    char token[256];

    if (fp == NULL || cantidad == NULL)
        return 0;

    *cantidad = 0;

    while (fscanf(fp, "%255s", token) == 1)
    {
        int existe = 0;
        if (es_numero(token))
            continue;

        for (int i = 0; i < *cantidad; i++)
        {
            if (strcmp(monedas[i], token) == 0)
            {
                existe = 1;
                break;
            }
        }

        if (!existe && *cantidad < MAX_MONEDAS)
        {
            size_t n = strlen(token);
            if (n >= MAX_NOMBRE)
                n = MAX_NOMBRE - 1;
            memcpy(monedas[*cantidad], token, n);
            monedas[*cantidad][n] = '\0';
            (*cantidad)++;
        }
    }

    fclose(fp);
    return *cantidad > 0;
}

static void imprimir_panel(const char *moneda, const BigIntArray *denom, const BigIntArray *stock)
{
    printf("\n==============================================\n");
    printf("Panel Administrador (portable) - moneda: %s\n", moneda);
    printf("==============================================\n");
    for (size_t i = 0; i < denom->len; i++)
        printf("[%zu] Denom %s c -> stock %s\n", i + 1, denom->items[i].digits,
               stock->items[i].digits);
    printf("==============================================\n");
}

static int pedir_indice(size_t max, size_t *indice)
{
    char buffer[64];
    char *fin;
    long v;

    printf("Indice (1-%zu): ", max);
    if (!leer_linea(buffer, sizeof(buffer)))
        return -1;

    v = strtol(buffer, &fin, 10);
    if (*fin != '\0' || v < 1 || (size_t)v > max)
        return 0;

    *indice = (size_t)(v - 1);
    return 1;
}

static int pedir_cantidad(BigInt *delta)
{
    char buffer[2048];
    BigInt tmp = {0};

    printf("Cantidad (entero no negativo): ");
    if (!leer_linea(buffer, sizeof(buffer)))
        return -1;

    if (!bigint_init(&tmp, buffer))
        return 0;

    bigint_free(delta);
    *delta = tmp;
    return 1;
}

// An interactive calculation is a preview until the operator explicitly
// confirms consumption. All committed changes are checked against the latest
// persisted inventory under the same cross-process lock as the CLI.
namespace
{
struct OwnedNumber
{
    BigInt value{};
    ~OwnedNumber()
    {
        bigint_free(&value);
    }
    OwnedNumber() = default;
    OwnedNumber(const OwnedNumber &) = delete;
    OwnedNumber &operator=(const OwnedNumber &) = delete;
};

struct OwnedNumbers
{
    BigIntArray value{};
    ~OwnedNumbers()
    {
        bigint_array_free(&value);
    }
    OwnedNumbers() = default;
    OwnedNumbers(const OwnedNumbers &) = delete;
    OwnedNumbers &operator=(const OwnedNumbers &) = delete;
};

struct CoinRange
{
    size_t minimum = 0;
    size_t maximum = std::numeric_limits<size_t>::max();
};

bool parse_count(const std::string &text, size_t &result)
{
    if (text.empty())
        return false;
    size_t value = 0;
    for (char digit : text)
    {
        if (digit < '0' || digit > '9')
            return false;
        const size_t n = static_cast<size_t>(digit - '0');
        if (value > (std::numeric_limits<size_t>::max() - n) / 10)
            return false;
        value = value * 10 + n;
    }
    if (value == std::numeric_limits<size_t>::max())
        return false;
    result = value;
    return true;
}

bool parse_range(const std::string &text, CoinRange &result)
{
    result = {};
    if (text.empty())
        return true;
    if (text.front() == '=')
    {
        if (!parse_count(text.substr(1), result.minimum))
            return false;
        result.maximum = result.minimum;
        return true;
    }

    const auto dash = text.find('-');
    if (dash == std::string::npos)
        return parse_count(text, result.maximum);

    return parse_count(text.substr(0, dash), result.minimum) &&
           parse_count(text.substr(dash + 1), result.maximum) && result.minimum <= result.maximum;
}

const char *tr(const char *es, const char *en)
{
    return progvoraz_tr(es, en);
}

bool read_text(const char *prompt, std::string &value)
{
    std::cout << prompt << std::flush;
    return static_cast<bool>(std::getline(std::cin, value));
}

void print_summary(const BigIntArray &denom, const BigIntArray &stock)
{
    OwnedNumber pieces, value;
    if (!bigint_init(&pieces.value, "0") || !bigint_init(&value.value, "0"))
        return;

    for (size_t i = 0; i < denom.len; ++i)
    {
        OwnedNumber subtotal;
        if (!bigint_add(&pieces.value, &stock.items[i], &pieces.value) ||
            !bigint_multiply(&denom.items[i], &stock.items[i], &subtotal.value) ||
            !bigint_add(&value.value, &subtotal.value, &value.value))
        {
            printf("%s\n", tr("Error calculando resumen.", "Error calculating summary."));
            return;
        }
    }

    printf("%s=%s | %s=%s\n", tr("Piezas", "Pieces"), pieces.value.digits,
           tr("ValorCentimos", "ValueCents"), value.value.digits);
}

void print_change(const BigIntArray &denom, const BigIntArray &solution)
{
    OwnedNumber pieces;
    if (!bigint_init(&pieces.value, "0"))
        return;

    for (size_t i = 0; i < solution.len; ++i)
    {
        if (!bigint_add(&pieces.value, &solution.items[i], &pieces.value))
            return;
        if (!bigint_is_zero(&solution.items[i]))
            printf("  %s c: %s\n", denom.items[i].digits, solution.items[i].digits);
    }
    printf("%s=%s\n", tr("Total piezas", "Total pieces"), pieces.value.digits);
}

// Read complete arbitrary-precision vectors before touching persistent stock.
bool read_counts(const BigIntArray &denom, OwnedNumbers &counts, const char *label)
{
    if (!bigint_array_create(&counts.value, denom.len))
        throw std::runtime_error("No se pudo reservar el vector");
    std::cout << label << '\n';
    for (size_t i = 0; i < denom.len; ++i)
    {
        std::string input;
        std::string prompt = std::string(denom.items[i].digits) + " c: ";
        if (!read_text(prompt.c_str(), input))
            return false;
        if (!es_numero(input.c_str()) || input.find('\0') != std::string::npos ||
            !bigint_init(&counts.value.items[i], input.c_str()))
            throw std::invalid_argument("Cantidad invalida");
    }
    return true;
}

bool total_value(const BigIntArray &denom, const BigIntArray &counts, BigInt *total)
{
    if (denom.len != counts.len || !bigint_init(total, "0"))
        return false;
    for (size_t i = 0; i < denom.len; ++i)
    {
        OwnedNumber subtotal;
        if (!bigint_multiply(&denom.items[i], &counts.items[i], &subtotal.value) ||
            !bigint_add(total, &subtotal.value, total))
            return false;
    }
    return true;
}

bool specific_exchange(const char *name, const BigIntArray &denom, BigIntArray &stock, bool limited)
{
    OwnedNumbers received, returned, persisted;
    OwnedNumber incoming, outgoing;
    if (!read_counts(denom, received, tr("Piezas recibidas:", "Received pieces:")) ||
        !read_counts(denom, returned, tr("Piezas devueltas:", "Returned pieces:")))
        return false;

    if (!total_value(denom, received.value, &incoming.value) ||
        !total_value(denom, returned.value, &outgoing.value))
        throw std::runtime_error("No se pudo calcular el valor");
    if (bigint_compare(&incoming.value, &outgoing.value) != 0)
    {
        printf("%s\n", tr("Cambio especifico rechazado: valores diferentes.",
                          "Specific exchange rejected: unequal values."));
        return true;
    }

    printf("%s=%s\n", tr("Valor del cambio", "Exchange value"), incoming.value.digits);
    if (!limited)
        return true;

    std::string confirmation;
    if (!read_text(tr("Confirmar intercambio (s/n): ", "Confirm exchange (y/n): "), confirmation))
        return false;
    if (confirmation != "s" && confirmation != "S" && confirmation != "y" && confirmation != "Y")
        return true;

    if (!intercambiar_stock_moneda_transaccional(name, &received.value, &returned.value,
                                                 &persisted.value))
    {
        printf("%s\n", tr("Cambio especifico rechazado: inventario insuficiente o modificado.",
                          "Specific exchange rejected: insufficient or changed inventory."));
        return true;
    }

    bigint_array_free(&stock);
    stock = persisted.value;
    persisted.value = {};
    printf("%s\n", tr("Cambio especifico aplicado.", "Specific exchange applied."));
    return true;
}

// The conversion is a read-only preview. Even when target stock is used as
// a constraint, the operation must not consume any inventory.
bool convert_currency()
{
    std::string from, to, amount, use_stock;
    if (!read_text(tr("Moneda origen: ", "Source currency: "), from) ||
        !read_text(tr("Monto en centimos: ", "Amount in cents: "), amount) ||
        !read_text(tr("Moneda destino: ", "Target currency: "), to) ||
        !read_text(tr("Usar stock destino (s/n): ", "Use target stock (y/n): "), use_stock))
        return false;

    const std::string source_key = progvoraz_map_currency_key(from.c_str());
    const std::string target_key = progvoraz_map_currency_key(to.c_str());
    const std::string source = iso_code(source_key), target = iso_code(target_key);
    const char *mode = getenv("PROGVORAZ_EXCHANGE_SOURCE");
    std::optional<std::string> remote;
    if (!mode || strcmp(mode, "stub") != 0)
        remote = fetch_reference_rate(source, target);
    const DecimalRate rate =
        remote ? parse_decimal_rate(*remote, true) : read_stub_rate(source, target);
    const std::string converted = convert_cents(amount, rate);
    OwnedNumber destination;
    OwnedNumbers denom, stock, solution;
    if (!bigint_init(&destination.value, converted.c_str()) ||
        !cargar_denominaciones_moneda(target_key.c_str(), &denom.value))
        throw std::runtime_error("Moneda destino invalida");

    const bool limited =
        use_stock == "s" || use_stock == "S" || use_stock == "y" || use_stock == "Y";
    int solved = 0;
    if (limited)
    {
        if (!cargar_stock_moneda(target_key.c_str(), &stock.value) ||
            stock.value.len != denom.value.len)
            throw std::runtime_error("Inventario destino invalido");
        solved = calcular_cambio_optimo_stock(&destination.value, &denom.value, &stock.value,
                                              &solution.value);
    }
    else
        solved = calcular_cambio_optimo(&destination.value, &denom.value, &solution.value);

    if (!solved)
    {
        printf("%s\n", tr("Sin solucion exacta en moneda destino.",
                          "No exact solution in target currency."));
        return true;
    }
    printf("Origen=%s Destino=%s Tasa=%s\n", amount.c_str(), converted.c_str(),
           rate.printable.c_str());
    print_change(denom.value, solution.value);
    return true;
}

// The noninteractive CLI already implements protected destinations, staged
// atomic exports and validated restore. Invoke its in-process entry point with
// fixed arguments rather than duplicating that logic or invoking a shell.
bool global_operation(const char *action)
{
    const char *flag = nullptr;
    const char *path = nullptr;
    bool restoring = false;
    if (progvoraz_cmd_is_snapshot(action))
    {
        flag = "--snapshot-stock";
        path = "stock_snapshot.txt";
    }
    else if (progvoraz_cmd_is_restore(action))
    {
        flag = "--restore-stock";
        path = "stock_snapshot.txt";
        restoring = true;
        std::string confirm;
        if (!read_text(tr("Confirmar restauracion (s/n): ", "Confirm restore (y/n): "), confirm) ||
            (confirm != "s" && confirm != "S" && confirm != "y" && confirm != "Y"))
            return true;
    }
    else if (progvoraz_cmd_is_report(action))
    {
        flag = "--export-report";
        path = "reporte_global.txt";
    }
    else if (progvoraz_cmd_is_json(action))
    {
        flag = "--export-stock-json";
        path = "stock_out.json";
    }
    else
        return false;

    std::string program("progvoraz_gui"), option(flag), destination(path);
    char *args[] = {program.data(), option.data(), destination.data(), nullptr};
    if (run_portable_cli(3, args) == 0)
        printf("%s: %s\n",
               restoring ? tr("Stock restaurado", "Stock restored")
                         : tr("Archivo generado", "File generated"),
               path);
    else
        printf("%s\n", tr("Operacion rechazada.", "Operation rejected."));
    return true;
}

void show_history()
{
    std::ifstream history("historial.txt");
    std::string line;
    if (!history)
    {
        printf("%s\n", tr("No hay transacciones registradas.", "No recorded transactions."));
        return;
    }
    while (std::getline(history, line))
        std::cout << line << '\n';
}

// Return false only on EOF so the caller can release its selected-currency
// state and exit rather than repeatedly prompting a closed input stream.
bool calculate_change(const char *name, const BigIntArray &denom, BigIntArray &stock, bool limited,
                      bool with_range, bool cash_register = false)
{
    OwnedNumber amount, covered, missing;
    OwnedNumbers solution;
    std::string input;
    CoinRange range;

    if (cash_register)
    {
        OwnedNumber price, payment;
        if (!read_text(tr("Precio en centimos: ", "Price in cents: "), input))
            return false;
        if (input.find('\0') != std::string::npos || !es_numero(input.c_str()) ||
            !bigint_init(&price.value, input.c_str()))
        {
            printf("%s\n", tr("Precio invalido.", "Invalid price."));
            return true;
        }

        if (!read_text(tr("Pago en centimos: ", "Payment in cents: "), input))
            return false;
        if (input.find('\0') != std::string::npos || !es_numero(input.c_str()) ||
            !bigint_init(&payment.value, input.c_str()))
        {
            printf("%s\n", tr("Pago invalido.", "Invalid payment."));
            return true;
        }

        if (bigint_compare(&payment.value, &price.value) < 0)
        {
            printf("%s\n", tr("Pago insuficiente.", "Insufficient payment."));
            return true;
        }

        if (!bigint_subtract(&payment.value, &price.value, &amount.value))
        {
            printf("%s\n", tr("Error calculando devolucion.", "Error calculating change."));
            return true;
        }

        printf("%s=%s\n", tr("Devolucion", "Change due"), amount.value.digits);
        // A sale records the change due; denominations of the payment are not
        // known. Only the returned pieces may be consumed by this operation.
        if (bigint_is_zero(&amount.value))
            return true;
    }
    else
    {
        if (!read_text(tr("Monto en centimos: ", "Amount in cents: "), input))
            return false;
        if (input.find('\0') != std::string::npos || !es_numero(input.c_str()) ||
            !bigint_init(&amount.value, input.c_str()))
        {
            printf("%s\n", tr("Monto invalido.", "Invalid amount."));
            return true;
        }
    }

    if (with_range)
    {
        if (!read_text(tr("Rango (max, min-max, =exacto): ", "Range (max, min-max, =exact): "),
                       input))
            return false;
        if (!parse_range(input, range))
        {
            printf("%s\n", tr("Rango invalido.", "Invalid range."));
            return true;
        }
    }

    if (limited)
    {
        if (!cargar_stock_moneda(name, &stock) || stock.len != denom.len)
        {
            printf("%s\n", tr("Inventario no disponible.", "Inventory unavailable."));
            return true;
        }
    }

    const int exact =
        limited ? calcular_cambio_optimo_stock_con_rango(
                      &amount.value, &denom, &stock, range.minimum, range.maximum, &solution.value)
                : calcular_cambio_optimo_con_rango(&amount.value, &denom, range.minimum,
                                                   range.maximum, &solution.value);

    if (exact)
    {
        printf("%s=%s\n", tr("Cambio exacto", "Exact change"), amount.value.digits);
    }
    else
    {
        const int nearest =
            limited
                ? calcular_cambio_cercano_stock_con_rango(&amount.value, &denom, &stock,
                                                          range.minimum, range.maximum,
                                                          &covered.value, &solution.value)
                : calcular_cambio_cercano_con_rango(&amount.value, &denom, range.minimum,
                                                    range.maximum, &covered.value, &solution.value);

        if (!nearest || !bigint_subtract(&amount.value, &covered.value, &missing.value))
        {
            printf("%s\n", tr("Sin solucion.", "No solution."));
            return true;
        }

        printf("%s=%s | %s=%s\n", tr("Cambio cercano", "Nearest change"), covered.value.digits,
               tr("Faltante", "Missing"), missing.value.digits);
    }

    print_change(denom, solution.value);

    // In unlimited mode neither exact nor nearest calculations modify stock.
    if (!limited)
        return true;

    if (!read_text(tr("Confirmar consumo (s/n): ", "Confirm consumption (y/n): "), input))
        return false;
    if (input != "s" && input != "S" && input != "y" && input != "Y")
        return true;

    OwnedNumbers persisted;
    if (!consumir_stock_moneda_transaccional(name, &solution.value, &persisted.value))
    {
        printf("%s\n",
               tr("Inventario insuficiente o modificado.", "Insufficient or changed inventory."));
        // Keep the last valid snapshot if a concurrent reload fails.
        cargar_stock_moneda(name, &stock);
        return true;
    }

    bigint_array_free(&stock);
    stock = persisted.value;
    persisted.value = {};
    printf("%s\n", tr("Stock actualizado correctamente.", "Stock updated successfully."));
    return true;
}
} // namespace

int main(void)
{
#if defined(__APPLE__)
    const char *so = "macOS";
#elif defined(__linux__)
    const char *so = "Linux";
#elif defined(__FreeBSD__)
    const char *so = "FreeBSD";
#elif defined(__OpenBSD__)
    const char *so = "OpenBSD";
#elif defined(__NetBSD__)
    const char *so = "NetBSD";
#elif defined(__sun)
    const char *so = "Solaris";
#else
    const char *so = "Unix-like";
#endif
    char monedas[MAX_MONEDAS][MAX_NOMBRE];
    int nMonedas = 0;
    bool limited = true;
    progvoraz_locale_init_from_env();

    printf("ProgVoraz GUI portable iniciado en %s\n", so);
    printf("Nota: en este SO se usa panel administrador en terminal (sin WinAPI).\n");

    if (!cargar_nombres_moneda(monedas, &nMonedas))
    {
        printf("No se pudieron cargar monedas desde monedas.txt\n");
        return 1;
    }

    while (1)
    {
        char entrada[128];
        char cmd[128];
        BigIntArray denom = {};
        BigIntArray stock = {};
        int idxMoneda = -1;

        printf("\nMonedas disponibles:\n");
        for (int i = 0; i < nMonedas; i++)
            printf("  [%d] %s\n", i + 1, monedas[i]);

        printf("Selecciona moneda por indice o nombre (o salir): ");
        if (!leer_linea(entrada, sizeof(entrada)))
            break;

        strncpy(cmd, entrada, sizeof(cmd) - 1);
        cmd[sizeof(cmd) - 1] = '\0';
        a_minusculas(cmd);
        if (progvoraz_cmd_is_exit(cmd))
            break;
        if (global_operation(cmd))
            continue;

        {
            char *fin;
            long v = strtol(entrada, &fin, 10);
            if (*fin == '\0' && v >= 1 && v <= nMonedas)
                idxMoneda = (int)(v - 1);
        }

        if (idxMoneda < 0)
        {
            for (int i = 0; i < nMonedas; i++)
            {
                if (strcmp(monedas[i], progvoraz_map_currency_key(entrada)) == 0)
                {
                    idxMoneda = i;
                    break;
                }
            }
        }

        if (idxMoneda < 0)
        {
            printf("Moneda invalida.\n");
            continue;
        }

        if (!cargar_denominaciones_moneda(monedas[idxMoneda], &denom) ||
            !cargar_stock_moneda(monedas[idxMoneda], &stock) || denom.len != stock.len ||
            !validar_consistencia_moneda(monedas[idxMoneda]))
        {
            printf("No se pudo cargar denominaciones/stock para esa moneda.\n");
            bigint_array_free(&denom);
            bigint_array_free(&stock);
            continue;
        }

        while (1)
        {
            char accion[32];
            size_t idxDen = 0;
            BigInt delta = {0};
            int esSuma;

            imprimir_panel(monedas[idxMoneda], &denom, &stock);
            printf(
                "%s",
                tr("Accion (calcular/caja/limite/especifico/convertir/historial/resumen/snapshot/restaurar/reporte/json/modo/anadir/quitar/volver/salir): ",
                   "Action (calculate/register/limit/specific/convert/history/summary/snapshot/restore/report/json/mode/add/remove/back/exit): "));
            if (!leer_linea(accion, sizeof(accion)))
            {
                bigint_free(&delta);
                bigint_array_free(&denom);
                bigint_array_free(&stock);
                return 0;
            }

            a_minusculas(accion);
            if (progvoraz_cmd_is_exit(accion))
            {
                bigint_free(&delta);
                bigint_array_free(&denom);
                bigint_array_free(&stock);
                return 0;
            }
            if (progvoraz_cmd_is_back(accion))
            {
                bigint_free(&delta);
                break;
            }

            if (progvoraz_cmd_is_mode(accion))
            {
                std::string mode;
                if (!read_text(tr("Modo (limitado/ilimitado): ", "Mode (limited/unlimited): "),
                               mode))
                    break;
                if (progvoraz_cmd_is_limited(mode.c_str()))
                    limited = true;
                else if (progvoraz_cmd_is_unlimited(mode.c_str()))
                    limited = false;
                else
                    printf("%s\n", tr("Modo invalido.", "Invalid mode."));
                continue;
            }

            if (progvoraz_cmd_is_summary(accion))
            {
                print_summary(denom, stock);
                continue;
            }

            if (progvoraz_cmd_is_calculate(accion) || progvoraz_cmd_is_limit(accion) ||
                progvoraz_cmd_is_register(accion))
            {
                if (!calculate_change(monedas[idxMoneda], denom, stock, limited,
                                      progvoraz_cmd_is_limit(accion),
                                      progvoraz_cmd_is_register(accion)))
                    break;
                continue;
            }

            if (global_operation(accion))
            {
                // A successful restore can change all quantities. Never
                // render an outdated or dimensionally inconsistent snapshot.
                if (!cargar_stock_moneda(monedas[idxMoneda], &stock) || stock.len != denom.len)
                    break;
                continue;
            }

            if (progvoraz_cmd_is_specific(accion) || progvoraz_cmd_is_convert(accion))
            {
                try
                {
                    bool completed =
                        progvoraz_cmd_is_specific(accion)
                            ? specific_exchange(monedas[idxMoneda], denom, stock, limited)
                            : convert_currency();
                    if (!completed)
                        break;
                }
                catch (const std::exception &error)
                {
                    printf("Error: %s\n", error.what());
                }
                continue;
            }

            if (progvoraz_cmd_is_history(accion))
            {
                show_history();
                continue;
            }

            if (!limited)
            {
                printf("%s\n", tr("Accion invalida en modo ilimitado.",
                                  "Invalid action in unlimited mode."));
                continue;
            }

            if (progvoraz_cmd_is_add(accion))
                esSuma = 1;
            else if (progvoraz_cmd_is_remove(accion))
                esSuma = 0;
            else
            {
                printf("Accion invalida.\n");
                bigint_free(&delta);
                continue;
            }

            if (pedir_indice(denom.len, &idxDen) <= 0)
            {
                printf("Indice invalido.\n");
                bigint_free(&delta);
                continue;
            }

            if (pedir_cantidad(&delta) <= 0)
            {
                printf("Cantidad invalida.\n");
                bigint_free(&delta);
                continue;
            }

            BigIntArray persisted = {};
            if (!ajustar_stock_moneda_transaccional(monedas[idxMoneda], idxDen, &delta, esSuma,
                                                    &persisted))
            {
                printf("Inventario insuficiente, modificado o error al guardar.\n");
                cargar_stock_moneda(monedas[idxMoneda], &stock);
            }
            else
            {
                bigint_array_free(&stock);
                stock = persisted;
                printf("Stock actualizado correctamente.\n");
            }

            bigint_free(&delta);
        }

        bigint_array_free(&denom);
        bigint_array_free(&stock);
    }

    return 0;
}

#else
int main(void)
{
    return 0;
}
#endif
