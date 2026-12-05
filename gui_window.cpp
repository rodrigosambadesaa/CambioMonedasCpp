#ifdef _WIN32
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "bigint.h"
#include "moneda_gestion.h"
#include "algoritmo_cambio.h"
#include "exchange_api.h"
#include "progvoraz_locale.h"
#include "portable_cli.h"
#include <fstream>
#include <deque>
#include <stdexcept>
#include <string>
#include <limits>
#include <vector>
#include <sstream>

#define MAX_MONEDAS 32
#define MAX_NOMBRE 32

#define ID_COMBO_MONEDA 1001
#define ID_BTN_CARGAR 1002
#define ID_LIST_STOCK 1003
#define ID_COMBO_DENOM 1004
#define ID_EDIT_CANTIDAD 1005
#define ID_BTN_AGREGAR 1006
#define ID_BTN_QUITAR 1007
#define ID_BTN_RECARGAR 1008
#define ID_EDIT_MONTO 1009
#define ID_BTN_CALCULAR 1010
#define ID_LIST_RESULTADO 1011
#define ID_RADIO_LIMITADO 1012
#define ID_RADIO_ILIMITADO 1013
#define ID_EDIT_RANGE 1014
#define ID_CHECK_REGISTER 1015
#define ID_EDIT_PAYMENT 1016
#define ID_EDIT_RECEIVED 1017
#define ID_EDIT_RETURNED 1018
#define ID_BTN_SPECIFIC 1019
#define ID_BTN_SUMMARY 1020
#define ID_EDIT_BATCH 1021
#define ID_BTN_BATCH_ADD 1022
#define ID_BTN_BATCH_REMOVE 1023
#define ID_EDIT_FX_FROM 1024
#define ID_EDIT_FX_AMOUNT 1025
#define ID_CHECK_FX_STOCK 1026
#define ID_BTN_FX 1027
#define ID_BTN_HISTORY 1028
#define ID_BTN_SNAPSHOT 1029
#define ID_BTN_RESTORE 1030
#define ID_BTN_REPORT 1031
#define ID_BTN_JSON 1032

static HWND g_comboMoneda;
static HWND g_listStock;
static HWND g_comboDenom;
static HWND g_editCantidad;
static HWND g_btnAgregar;
static HWND g_btnQuitar;
static HWND g_btnCargar;
static HWND g_btnRecargar;
static HWND g_editMonto;
static HWND g_btnCalcular;
static HWND g_listResultado;
static HWND g_radioLimitado;
static HWND g_radioIlimitado;
static HWND g_editRange;
static HWND g_checkRegister;
static HWND g_editPayment;
static HWND g_editReceived;
static HWND g_editReturned;
static HWND g_editBatch;
static HWND g_btnBatchAdd;
static HWND g_btnBatchRemove;
static HWND g_editFxFrom;
static HWND g_editFxAmount;
static HWND g_checkFxStock;

static char g_monedas[MAX_MONEDAS][MAX_NOMBRE];
static int g_monedasCount = 0;
static int g_monedaActiva = -1;
static int g_modo_stock_limitado = 1;

static BigIntArray g_denom = {};
static BigIntArray g_stock = {};

static int es_numero(const char *s)
{
    size_t i;

    if (s == NULL || s[0] == '\0')
        return 0;

    for (i = 0; s[i] != '\0'; i++)
    {
        if (!isdigit((unsigned char)s[i]))
            return 0;
    }

    return 1;
}

static void liberar_datos_moneda(void)
{
    bigint_array_free(&g_denom);
    bigint_array_free(&g_stock);
    g_monedaActiva = -1;
}

static int cargar_nombres_moneda(void)
{
    FILE *fp = fopen("monedas.txt", "r");
    char token[256];

    g_monedasCount = 0;
    if (fp == NULL)
        return 0;

    while (fscanf(fp, "%255s", token) == 1)
    {
        if (!es_numero(token))
        {
            int yaExiste = 0;
            for (int i = 0; i < g_monedasCount; i++)
            {
                if (strcmp(g_monedas[i], token) == 0)
                {
                    yaExiste = 1;
                    break;
                }
            }

            if (!yaExiste && g_monedasCount < MAX_MONEDAS)
            {
                size_t n = strlen(token);
                if (n >= MAX_NOMBRE)
                    n = MAX_NOMBRE - 1;
                memcpy(g_monedas[g_monedasCount], token, n);
                g_monedas[g_monedasCount][n] = '\0';
                g_monedasCount++;
            }
        }
    }

    fclose(fp);
    return g_monedasCount > 0;
}

static void refrescar_combo_monedas(void)
{
    SendMessageA(g_comboMoneda, CB_RESETCONTENT, 0, 0);

    for (int i = 0; i < g_monedasCount; i++)
        SendMessageA(g_comboMoneda, CB_ADDSTRING, 0, (LPARAM)g_monedas[i]);

    if (g_monedasCount > 0)
        SendMessageA(g_comboMoneda, CB_SETCURSEL, 0, 0);
}

static void mostrar_error(const char *titulo, const char *mensaje)
{
    MessageBoxA(NULL, mensaje, titulo, MB_ICONERROR | MB_OK);
}

static void mostrar_info(const char *titulo, const char *mensaje)
{
    MessageBoxA(NULL, mensaje, titulo, MB_ICONINFORMATION | MB_OK);
}

static void limpiar_resultado_cambio(void)
{
    SendMessageA(g_listResultado, LB_RESETCONTENT, 0, 0);
    SendMessageA(g_listResultado, LB_SETHORIZONTALEXTENT, 0, 0);
}

static void configurar_modo_stock(int limitado)
{
    g_modo_stock_limitado = limitado ? 1 : 0;

    SendMessageA(g_radioLimitado, BM_SETCHECK, g_modo_stock_limitado ? BST_CHECKED : BST_UNCHECKED,
                 0);
    SendMessageA(g_radioIlimitado, BM_SETCHECK, g_modo_stock_limitado ? BST_UNCHECKED : BST_CHECKED,
                 0);

    EnableWindow(g_comboDenom, g_modo_stock_limitado);
    EnableWindow(g_editCantidad, g_modo_stock_limitado);
    EnableWindow(g_btnAgregar, g_modo_stock_limitado);
    EnableWindow(g_btnQuitar, g_modo_stock_limitado);
    EnableWindow(g_editBatch, g_modo_stock_limitado);
    EnableWindow(g_btnBatchAdd, g_modo_stock_limitado);
    EnableWindow(g_btnBatchRemove, g_modo_stock_limitado);
}

static void ajustar_scroll_horizontal_lista(HWND lista, int max_chars)
{
    int extent = max_chars * 8;
    if (extent < 0)
        extent = 0;
    SendMessageA(lista, LB_SETHORIZONTALEXTENT, (WPARAM)extent, 0);
}

static void refrescar_lista_stock(void)
{
    char linea[512];
    int max_chars = 0;

    SendMessageA(g_listStock, LB_RESETCONTENT, 0, 0);
    SendMessageA(g_comboDenom, CB_RESETCONTENT, 0, 0);

    if (g_denom.items == NULL)
        return;

    for (size_t i = 0; i < g_denom.len; i++)
    {
        if (g_modo_stock_limitado && g_stock.items != NULL && i < g_stock.len)
            snprintf(linea, sizeof(linea), "Denom %s c -> stock %s", g_denom.items[i].digits,
                     g_stock.items[i].digits);
        else
            snprintf(linea, sizeof(linea), "Denom %s c -> stock ilimitado",
                     g_denom.items[i].digits);

        if ((int)strlen(linea) > max_chars)
            max_chars = (int)strlen(linea);

        SendMessageA(g_listStock, LB_ADDSTRING, 0, (LPARAM)linea);
        SendMessageA(g_comboDenom, CB_ADDSTRING, 0, (LPARAM)g_denom.items[i].digits);
    }

    ajustar_scroll_horizontal_lista(g_listStock, max_chars + 4);

    if (g_denom.len > 0)
        SendMessageA(g_comboDenom, CB_SETCURSEL, 0, 0);

    limpiar_resultado_cambio();
}

// Read the entire edit control, not a silently truncated fixed buffer.
static std::string read_edit(HWND edit)
{
    const int length = GetWindowTextLengthA(edit);
    if (length <= 0 || length > 100000)
        return {};
    std::vector<char> buffer(static_cast<size_t>(length) + 1);
    const int copied = GetWindowTextA(edit, buffer.data(), length + 1);
    return copied == length ? std::string(buffer.data(), static_cast<size_t>(copied))
                            : std::string{};
}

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

struct OwnedArray
{
    BigIntArray value{};
    ~OwnedArray()
    {
        bigint_array_free(&value);
    }
    OwnedArray() = default;
    OwnedArray(const OwnedArray &) = delete;
    OwnedArray &operator=(const OwnedArray &) = delete;
};

bool parse_count(const std::string &text, size_t &result)
{
    if (text.empty())
        return false;
    size_t number = 0;
    for (char digit : text)
    {
        if (digit < '0' || digit > '9')
            return false;
        size_t value = static_cast<size_t>(digit - '0');
        if (number > ((std::numeric_limits<size_t>::max)() - value) / 10)
            return false;
        number = number * 10 + value;
    }
    if (number == (std::numeric_limits<size_t>::max)())
        return false;
    result = number;
    return true;
}

bool parse_range(const std::string &text, size_t &minimum, size_t &maximum)
{
    minimum = 0;
    maximum = (std::numeric_limits<size_t>::max)();
    if (text.empty())
        return true;
    if (text.front() == '=')
    {
        if (!parse_count(text.substr(1), minimum))
            return false;
        maximum = minimum;
        return true;
    }
    const auto dash = text.find('-');
    if (dash == std::string::npos)
        return parse_count(text, maximum);

    return parse_count(text.substr(0, dash), minimum) &&
           parse_count(text.substr(dash + 1), maximum) && minimum <= maximum;
}

void add_result(const std::string &line, int &max_chars)
{
    SendMessageA(g_listResultado, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    if (line.size() > static_cast<size_t>(max_chars))
        max_chars = static_cast<int>(line.size());
}
} // namespace

static int calcular_y_mostrar_cambio(void)
{
    OwnedNumber amount, payment, covered, missing, pieces;
    OwnedArray solution;
    size_t minimum = 0, maximum = 0;
    int max_chars = 0;

    if (g_monedaActiva < 0)
    {
        mostrar_error("Cambio", "Primero carga una moneda.");
        return 0;
    }

    const std::string text = read_edit(g_editMonto);
    if (!es_numero(text.c_str()) || !bigint_init(&amount.value, text.c_str()))
    {
        mostrar_error("Cambio", "Monto o precio invalido.");
        return 0;
    }

    if (SendMessageA(g_checkRegister, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        const std::string paid = read_edit(g_editPayment);
        if (!es_numero(paid.c_str()) || !bigint_init(&payment.value, paid.c_str()) ||
            bigint_compare(&payment.value, &amount.value) < 0 ||
            !bigint_subtract(&payment.value, &amount.value, &amount.value))
        {
            mostrar_error("Caja", "Pago invalido o inferior al precio.");
            return 0;
        }
    }

    const std::string range = read_edit(g_editRange);
    if ((GetWindowTextLengthA(g_editRange) > 0 && range.empty()) ||
        !parse_range(range, minimum, maximum))
    {
        mostrar_error("Cambio", "Rango invalido. Usa max, min-max o =exacto.");
        return 0;
    }

    if (g_modo_stock_limitado)
    {
        // Refresh before calculating; the eventual transaction rechecks stock.
        if (!cargar_stock_moneda(g_monedas[g_monedaActiva], &g_stock) || g_stock.len != g_denom.len)
        {
            mostrar_error("Cambio", "Inventario no disponible.");
            return 0;
        }
        refrescar_lista_stock();
    }

    limpiar_resultado_cambio();
    add_result(std::string("Cambio solicitado: ") + amount.value.digits + " c", max_chars);

    // Reuse the production optimizer rather than a separate greedy GUI routine.
    const int exact =
        g_modo_stock_limitado
            ? calcular_cambio_optimo_stock_con_rango(&amount.value, &g_denom, &g_stock, minimum,
                                                     maximum, &solution.value)
            : calcular_cambio_optimo_con_rango(&amount.value, &g_denom, minimum, maximum,
                                               &solution.value);
    if (!exact)
    {
        const int nearest =
            g_modo_stock_limitado
                ? calcular_cambio_cercano_stock_con_rango(&amount.value, &g_denom, &g_stock,
                                                          minimum, maximum, &covered.value,
                                                          &solution.value)
                : calcular_cambio_cercano_con_rango(&amount.value, &g_denom, minimum, maximum,
                                                    &covered.value, &solution.value);
        if (!nearest || !bigint_subtract(&amount.value, &covered.value, &missing.value))
        {
            add_result("No existe devolucion con los parametros actuales.", max_chars);
            ajustar_scroll_horizontal_lista(g_listResultado, max_chars + 4);
            return 0;
        }
    }

    // Render a preview before any inventory mutation.
    const auto render = [&]
    {
        limpiar_resultado_cambio();
        add_result(std::string(exact ? "Cambio exacto: " : "Sugerencia cercana: ") +
                       (exact ? amount.value.digits : covered.value.digits) + " c",
                   max_chars);
        if (!exact)
            add_result(std::string("Faltante: ") + missing.value.digits + " c", max_chars);
        if (!bigint_init(&pieces.value, "0"))
            return;
        for (size_t i = 0; i < solution.value.len; ++i)
        {
            if (!bigint_add(&pieces.value, &solution.value.items[i], &pieces.value))
                return;
            if (!bigint_is_zero(&solution.value.items[i]))
                add_result(std::string(g_denom.items[i].digits) + " c -> " +
                               solution.value.items[i].digits,
                           max_chars);
        }
        add_result(std::string("Total piezas: ") + pieces.value.digits, max_chars);
        ajustar_scroll_horizontal_lista(g_listResultado, max_chars + 4);
    };
    render();

    if (g_modo_stock_limitado && pieces.value.digits && !bigint_is_zero(&pieces.value))
    {
        if (MessageBoxA(NULL, "Confirmar consumo de las monedas mostradas?", "Confirmar cambio",
                        MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) != IDYES)
        {
            add_result("Operacion cancelada: stock sin cambios.", max_chars);
            return 0;
        }
        if (!consumir_stock_moneda_transaccional(g_monedas[g_monedaActiva], &solution.value,
                                                 &g_stock))
        {
            add_result("Operacion rechazada: inventario insuficiente o modificado.", max_chars);
            mostrar_error("Cambio", "No se ha descontado stock.");
            return 0;
        }
        refrescar_lista_stock();
        render();
        add_result("Stock actualizado correctamente.", max_chars);
    }
    SetWindowTextA(g_editMonto, "");
    return 1;
}

static int cargar_moneda_seleccionada(void)
{
    int idx = (int)SendMessageA(g_comboMoneda, CB_GETCURSEL, 0, 0);

    if (idx < 0 || idx >= g_monedasCount)
        return 0;

    liberar_datos_moneda();

    if (!cargar_denominaciones_moneda(g_monedas[idx], &g_denom))
        return 0;
    if (g_modo_stock_limitado)
    {
        if (!cargar_stock_moneda(g_monedas[idx], &g_stock))
        {
            bigint_array_free(&g_denom);
            return 0;
        }

        if (g_denom.len != g_stock.len)
        {
            liberar_datos_moneda();
            return 0;
        }
    }

    g_monedaActiva = idx;
    refrescar_lista_stock();
    return 1;
}

static int leer_cantidad_delta(BigInt *delta)
{
    const std::string text = read_edit(g_editCantidad);
    return es_numero(text.c_str()) && bigint_init(delta, text.c_str());
}

static int aplicar_cambio_stock(int esSuma)
{
    if (!g_modo_stock_limitado)
    {
        mostrar_error("Administrador",
                      "El panel administrador solo aplica en modo stock limitado.");
        return 0;
    }

    int idxDenom;
    BigInt delta = {0};

    if (g_monedaActiva < 0)
    {
        mostrar_error("Administrador", "Primero carga una moneda.");
        return 0;
    }

    idxDenom = (int)SendMessageA(g_comboDenom, CB_GETCURSEL, 0, 0);
    if (idxDenom < 0 || (size_t)idxDenom >= g_stock.len)
    {
        mostrar_error("Administrador", "Selecciona una denominacion valida.");
        return 0;
    }

    if (!leer_cantidad_delta(&delta))
    {
        mostrar_error("Administrador", "Cantidad invalida. Usa un entero no negativo.");
        return 0;
    }

    BigIntArray persisted = {};
    if (!ajustar_stock_moneda_transaccional(g_monedas[g_monedaActiva], (size_t)idxDenom, &delta,
                                            esSuma, &persisted))
    {
        bigint_free(&delta);
        bigint_array_free(&g_stock);
        cargar_stock_moneda(g_monedas[g_monedaActiva], &g_stock);
        mostrar_error("Administrador", "Inventario insuficiente, modificado o no guardado.");
        return 0;
    }
    bigint_array_free(&g_stock);
    g_stock = persisted;
    bigint_free(&delta);

    SetWindowTextA(g_editCantidad, "");
    refrescar_lista_stock();
    mostrar_info("Administrador",
                 esSuma ? "Stock actualizado (suma)." : "Stock actualizado (resta).");
    return 1;
}

// Read one nonnegative integer for each denomination, preserving the
// denomination order shown in the stock panel. Reject incomplete vectors,
// extraneous values and invalid characters without touching inventory.
static bool read_counts(HWND control, OwnedArray &counts)
{
    std::istringstream input(read_edit(control));
    if (!bigint_array_create(&counts.value, g_denom.len))
        return false;

    std::string token;
    for (size_t i = 0; i < g_denom.len; ++i)
    {
        if (!(input >> token) || !es_numero(token.c_str()) ||
            !bigint_init(&counts.value.items[i], token.c_str()))
            return false;
    }
    return !(input >> token);
}

static bool total_value(const BigIntArray &counts, BigInt *total)
{
    if (!counts.items || counts.len != g_denom.len || !bigint_init(total, "0"))
        return false;

    for (size_t i = 0; i < counts.len; ++i)
    {
        OwnedNumber subtotal;
        if (!bigint_multiply(&g_denom.items[i], &counts.items[i], &subtotal.value) ||
            !bigint_add(total, &subtotal.value, total))
            return false;
    }
    return true;
}

static void show_summary()
{
    if (g_monedaActiva < 0)
    {
        mostrar_error("Resumen", "Primero carga una moneda.");
        return;
    }

    OwnedArray current;
    OwnedNumber pieces, value;
    if (!cargar_stock_moneda(g_monedas[g_monedaActiva], &current.value) ||
        current.value.len != g_denom.len || !bigint_init(&pieces.value, "0") ||
        !total_value(current.value, &value.value))
    {
        mostrar_error("Resumen", "No se pudo calcular el inventario actual.");
        return;
    }

    for (size_t i = 0; i < current.value.len; ++i)
    {
        if (!bigint_add(&pieces.value, &current.value.items[i], &pieces.value))
        {
            mostrar_error("Resumen", "Error de aritmetica.");
            return;
        }
    }

    limpiar_resultado_cambio();
    int width = 0;
    add_result(std::string("Moneda: ") + g_monedas[g_monedaActiva], width);
    add_result("Denominaciones: " + std::to_string(g_denom.len), width);
    add_result(std::string("Total piezas: ") + pieces.value.digits, width);
    add_result(std::string("Valor total en centimos: ") + value.value.digits, width);
    ajustar_scroll_horizontal_lista(g_listResultado, width + 4);
}

static void apply_specific()
{
    if (g_monedaActiva < 0)
    {
        mostrar_error("Cambio especifico", "Primero carga una moneda.");
        return;
    }

    OwnedArray received, returned;
    OwnedNumber incoming, outgoing;
    if (!read_counts(g_editReceived, received) || !read_counts(g_editReturned, returned))
    {
        mostrar_error("Cambio especifico",
                      "Introduce una cantidad por denominacion en cada cuadro.");
        return;
    }

    if (!total_value(received.value, &incoming.value) ||
        !total_value(returned.value, &outgoing.value))
    {
        mostrar_error("Cambio especifico", "No se pudieron calcular los valores.");
        return;
    }

    if (bigint_compare(&incoming.value, &outgoing.value) != 0)
    {
        mostrar_error("Cambio especifico", "Los valores monetarios deben ser iguales.");
        return;
    }

    int width = 0;
    const auto render = [&]
    {
        limpiar_resultado_cambio();
        add_result(std::string("Valor del intercambio: ") + incoming.value.digits + " c", width);
        for (size_t i = 0; i < g_denom.len; ++i)
        {
            if (bigint_is_zero(&received.value.items[i]) &&
                bigint_is_zero(&returned.value.items[i]))
                continue;
            add_result(std::string(g_denom.items[i].digits) + " c: +" +
                           received.value.items[i].digits + " / -" + returned.value.items[i].digits,
                       width);
        }
        ajustar_scroll_horizontal_lista(g_listResultado, width + 4);
    };
    render();

    if (g_modo_stock_limitado)
    {
        if (MessageBoxA(NULL, "Confirmar intercambio de las piezas mostradas?", "Cambio especifico",
                        MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) != IDYES)
        {
            add_result("Operacion cancelada: stock sin cambios.", width);
            return;
        }

        if (!intercambiar_stock_moneda_transaccional(g_monedas[g_monedaActiva], &received.value,
                                                     &returned.value, &g_stock))
        {
            add_result("Intercambio rechazado: inventario insuficiente o modificado.", width);
            mostrar_error("Cambio especifico", "No se ha modificado el inventario.");
            return;
        }
        refrescar_lista_stock();
        render();
        add_result("Intercambio aplicado y stock actualizado.", width);
    }
    else
        add_result("Intercambio validado sin modificar stock.", width);
}

// Verify denomination identity, not only count, before interpreting a vector
// entered against the currently displayed ordering.
static bool denominations_unchanged()
{
    if (g_monedaActiva < 0)
        return false;
    OwnedArray latest;
    if (!cargar_denominaciones_moneda(g_monedas[g_monedaActiva], &latest.value) ||
        latest.value.len != g_denom.len)
        return false;
    for (size_t i = 0; i < g_denom.len; ++i)
        if (bigint_compare(&latest.value.items[i], &g_denom.items[i]) != 0)
            return false;
    return true;
}

static void apply_batch(bool add)
{
    if (!g_modo_stock_limitado || g_monedaActiva < 0)
    {
        mostrar_error("Lote", "Carga una moneda en modo limitado.");
        return;
    }
    if (!denominations_unchanged())
    {
        mostrar_error("Lote", "Denominaciones modificadas. Recarga antes de continuar.");
        return;
    }

    OwnedArray deltas;
    OwnedNumber total;
    if (!read_counts(g_editBatch, deltas) || !total_value(deltas.value, &total.value))
    {
        mostrar_error("Lote", "Introduce una cantidad valida por denominacion.");
        return;
    }

    int width = 0;
    const auto render = [&]
    {
        limpiar_resultado_cambio();
        add_result(std::string(add ? "Entrada por lote: " : "Retirada por lote: ") +
                       total.value.digits + " c",
                   width);
        for (size_t i = 0; i < g_denom.len; ++i)
            if (!bigint_is_zero(&deltas.value.items[i]))
                add_result(std::string(g_denom.items[i].digits) + " c: " + (add ? "+" : "-") +
                               deltas.value.items[i].digits,
                           width);
        ajustar_scroll_horizontal_lista(g_listResultado, width + 4);
    };
    render();
    if (bigint_is_zero(&total.value))
    {
        add_result("Lote vacio: stock sin cambios.", width);
        return;
    }

    if (MessageBoxA(NULL, "Confirmar todas las cantidades del lote?", "Ajuste por lote",
                    MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) != IDYES)
    {
        add_result("Operacion cancelada: stock sin cambios.", width);
        return;
    }

    if (!denominations_unchanged() ||
        !ajustar_stock_lote_transaccional(g_monedas[g_monedaActiva], &deltas.value, add ? 1 : 0,
                                          &g_stock))
    {
        add_result("Lote rechazado: no se ha aplicado ninguna cantidad.", width);
        mostrar_error("Lote", "Inventario insuficiente o modificado.");
        return;
    }

    refrescar_lista_stock();
    render();
    add_result("Lote aplicado en una sola transaccion.", width);
    SetWindowTextA(g_editBatch, "");
}

// Currency conversion is a preview, never a stock transaction. Use the same
// exact decimal engine and offline fallback as the command-line interface.
static void convert_currency()
{
    if (g_monedaActiva < 0 || !denominations_unchanged())
    {
        mostrar_error("Conversion", "Carga o recarga la moneda destino.");
        return;
    }

    try
    {
        const std::string source_key = progvoraz_map_currency_key(read_edit(g_editFxFrom).c_str());
        const std::string source = iso_code(source_key);
        const std::string target = iso_code(g_monedas[g_monedaActiva]);
        const std::string amount = read_edit(g_editFxAmount);
        if (!es_numero(amount.c_str()) || source.empty() || target.empty())
            throw std::invalid_argument("Moneda o monto invalido");

        const char *mode = getenv("PROGVORAZ_EXCHANGE_SOURCE");
        std::optional<std::string> remote;
        if (!mode || strcmp(mode, "stub") != 0)
            remote = fetch_reference_rate(source, target);
        const DecimalRate rate =
            remote ? parse_decimal_rate(*remote, true) : read_stub_rate(source, target);
        const std::string converted = convert_cents(amount, rate);
        OwnedNumber destination;
        OwnedArray stock, solution;
        if (!bigint_init(&destination.value, converted.c_str()))
            throw std::runtime_error("Monto convertido invalido");

        const bool limited = SendMessageA(g_checkFxStock, BM_GETCHECK, 0, 0) == BST_CHECKED;
        int solved;
        if (limited)
        {
            if (!cargar_stock_moneda(g_monedas[g_monedaActiva], &stock.value) ||
                stock.value.len != g_denom.len)
                throw std::runtime_error("Inventario destino invalido");
            solved = calcular_cambio_optimo_stock(&destination.value, &g_denom, &stock.value,
                                                  &solution.value);
        }
        else
            solved = calcular_cambio_optimo(&destination.value, &g_denom, &solution.value);

        limpiar_resultado_cambio();
        int width = 0;
        add_result("Origen: " + source + " " + amount + " c", width);
        add_result("Destino: " + target + " " + converted + " c", width);
        add_result("Tasa exacta: " + rate.printable, width);
        if (!solved)
            add_result("Sin descomposicion exacta en moneda destino.", width);
        else
            for (size_t index = 0; index < solution.value.len; ++index)
                if (!bigint_is_zero(&solution.value.items[index]))
                    add_result(std::string(g_denom.items[index].digits) + " c -> " +
                                   solution.value.items[index].digits,
                               width);
        add_result("Conversion informativa: stock sin cambios.", width);
        ajustar_scroll_horizontal_lista(g_listResultado, width + 4);
    }
    catch (const std::exception &error)
    {
        mostrar_error("Conversion", error.what());
    }
}

// Read only the last 100 entries. Avoid constructing a list proportional to
// the size of the audit file and preserve the original chronological order.
static void show_history()
{
    std::ifstream input("historial.txt");
    std::deque<std::string> entries;
    std::string line;
    while (std::getline(input, line))
    {
        if (entries.size() == 100)
            entries.pop_front();
        entries.push_back(line);
    }
    limpiar_resultado_cambio();
    int width = 0;
    if (input.bad())
        add_result("No se pudo leer completamente el historial.", width);
    if (entries.empty())
        add_result("No hay transacciones registradas.", width);
    else
        for (const auto &entry : entries)
            add_result(entry, width);
    ajustar_scroll_horizontal_lista(g_listResultado, width + 4);
}

// Delegate to the existing protected CLI operations in-process. No shell
// invocation or alternate file-write implementation is needed.
static void run_global_operation(int id)
{
    const char *flag = nullptr;
    const char *path = nullptr;
    switch (id)
    {
    case ID_BTN_SNAPSHOT:
        flag = "--snapshot-stock";
        path = "stock_snapshot.txt";
        break;
    case ID_BTN_RESTORE:
        if (MessageBoxA(NULL, "Restaurar el inventario desde el snapshot?", "Restaurar",
                        MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
            return;
        flag = "--restore-stock";
        path = "stock_snapshot.txt";
        break;
    case ID_BTN_REPORT:
        flag = "--export-report";
        path = "reporte_global.txt";
        break;
    case ID_BTN_JSON:
        flag = "--export-stock-json";
        path = "stock_out.json";
        break;
    default:
        return;
    }

    std::string program("progvoraz_gui"), option(flag), destination(path);
    char *args[] = {program.data(), option.data(), destination.data(), nullptr};
    if (run_portable_cli(3, args) != 0)
    {
        mostrar_error(
            "Operacion rechazada",
            "No se pudo completar la operacion. El archivo protegido no se ha sobrescrito.");
        return;
    }

    if (id == ID_BTN_RESTORE && g_monedaActiva >= 0)
    {
        if (!cargar_moneda_seleccionada())
        {
            liberar_datos_moneda();
            refrescar_lista_stock();
            mostrar_error("Restaurar", "Snapshot restaurado, pero no se pudo recargar la moneda.");
            return;
        }
    }
    limpiar_resultado_cambio();
    int width = 0;
    add_result(std::string(id == ID_BTN_RESTORE ? "Stock restaurado: " : "Archivo generado: ") +
                   path,
               width);
    ajustar_scroll_horizontal_lista(g_listResultado, width + 4);
}

static void crear_controles(HWND hwnd)
{
    CreateWindowA("STATIC", "Panel Principal", WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 20, 220, 20,
                  hwnd, NULL, NULL, NULL);

    CreateWindowA("STATIC", "Moneda:", WS_CHILD | WS_VISIBLE, 20, 50, 60, 20, hwnd, NULL, NULL,
                  NULL);

    g_comboMoneda = CreateWindowA("COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 80, 48,
                                  180, 400, hwnd, (HMENU)ID_COMBO_MONEDA, NULL, NULL);

    g_btnCargar = CreateWindowA("BUTTON", "Cargar", WS_CHILD | WS_VISIBLE, 270, 47, 90, 24, hwnd,
                                (HMENU)ID_BTN_CARGAR, NULL, NULL);

    g_btnRecargar = CreateWindowA("BUTTON", "Recargar", WS_CHILD | WS_VISIBLE, 370, 47, 90, 24,
                                  hwnd, (HMENU)ID_BTN_RECARGAR, NULL, NULL);

    g_radioLimitado =
        CreateWindowA("BUTTON", "Stock limitado", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON, 20,
                      76, 130, 20, hwnd, (HMENU)ID_RADIO_LIMITADO, NULL, NULL);

    g_radioIlimitado =
        CreateWindowA("BUTTON", "Stock ilimitado", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON, 160,
                      76, 130, 20, hwnd, (HMENU)ID_RADIO_ILIMITADO, NULL, NULL);

    configurar_modo_stock(1);

    g_listStock = CreateWindowA(
        "LISTBOX", "", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_HSCROLL | WS_VSCROLL | LBS_NOTIFY, 20,
        102, 440, 140, hwnd, (HMENU)ID_LIST_STOCK, NULL, NULL);

    CreateWindowA("STATIC", "Panel Administrador", WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 250, 220,
                  20, hwnd, NULL, NULL, NULL);

    CreateWindowA("STATIC", "Denominacion:", WS_CHILD | WS_VISIBLE, 20, 285, 90, 20, hwnd, NULL,
                  NULL, NULL);

    g_comboDenom = CreateWindowA("COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 115, 282,
                                 150, 400, hwnd, (HMENU)ID_COMBO_DENOM, NULL, NULL);

    CreateWindowA("STATIC", "Cantidad:", WS_CHILD | WS_VISIBLE, 280, 285, 60, 20, hwnd, NULL, NULL,
                  NULL);

    g_editCantidad = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                                   345, 282, 115, 24, hwnd, (HMENU)ID_EDIT_CANTIDAD, NULL, NULL);

    g_btnAgregar = CreateWindowA("BUTTON", "Anadir", WS_CHILD | WS_VISIBLE, 190, 320, 120, 30, hwnd,
                                 (HMENU)ID_BTN_AGREGAR, NULL, NULL);

    g_btnQuitar = CreateWindowA("BUTTON", "Quitar", WS_CHILD | WS_VISIBLE, 320, 320, 120, 30, hwnd,
                                (HMENU)ID_BTN_QUITAR, NULL, NULL);

    CreateWindowA("STATIC", "Panel Devolucion", WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 365, 220, 20,
                  hwnd, NULL, NULL, NULL);

    CreateWindowA("STATIC", "Monto (centimos):", WS_CHILD | WS_VISIBLE, 20, 395, 100, 20, hwnd,
                  NULL, NULL, NULL);

    g_editMonto = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 125,
                                392, 190, 24, hwnd, (HMENU)ID_EDIT_MONTO, NULL, NULL);

    g_btnCalcular = CreateWindowA("BUTTON", "Calcular devolucion", WS_CHILD | WS_VISIBLE, 325, 391,
                                  135, 26, hwnd, (HMENU)ID_BTN_CALCULAR, NULL, NULL);

    CreateWindowA("STATIC", "Rango (max/min-max/=exacto):", WS_CHILD | WS_VISIBLE, 20, 425, 190, 20,
                  hwnd, NULL, NULL, NULL);
    g_editRange = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 215,
                                423, 245, 24, hwnd, (HMENU)ID_EDIT_RANGE, NULL, NULL);

    g_checkRegister =
        CreateWindowA("BUTTON", "Caja (monto = precio)", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                      20, 455, 180, 24, hwnd, (HMENU)ID_CHECK_REGISTER, NULL, NULL);
    CreateWindowA("STATIC", "Pago:", WS_CHILD | WS_VISIBLE, 215, 457, 45, 20, hwnd, NULL, NULL,
                  NULL);
    g_editPayment = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                                  265, 453, 195, 24, hwnd, (HMENU)ID_EDIT_PAYMENT, NULL, NULL);
    EnableWindow(g_editPayment, FALSE);
    g_listResultado = CreateWindowA(
        "LISTBOX", "", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_HSCROLL | WS_VSCROLL | LBS_NOTIFY, 20,
        490, 440, 150, hwnd, (HMENU)ID_LIST_RESULTADO, NULL, NULL);
    CreateWindowA("STATIC", "Cambio especifico", WS_CHILD | WS_VISIBLE, 485, 20, 330, 24, hwnd,
                  NULL, NULL, NULL);
    CreateWindowA("STATIC", "Recibidas: una cantidad por denominacion", WS_CHILD | WS_VISIBLE, 485,
                  50, 350, 24, hwnd, NULL, NULL, NULL);
    g_editReceived = CreateWindowA(
        "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL,
        485, 78, 340, 170, hwnd, (HMENU)ID_EDIT_RECEIVED, NULL, NULL);
    CreateWindowA("STATIC", "Devueltas: mismo orden que el inventario", WS_CHILD | WS_VISIBLE, 485,
                  265, 350, 24, hwnd, NULL, NULL, NULL);
    g_editReturned = CreateWindowA(
        "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL,
        485, 293, 340, 170, hwnd, (HMENU)ID_EDIT_RETURNED, NULL, NULL);
    CreateWindowA("BUTTON", "Aplicar intercambio", WS_CHILD | WS_VISIBLE, 485, 480, 160, 30, hwnd,
                  (HMENU)ID_BTN_SPECIFIC, NULL, NULL);
    CreateWindowA("BUTTON", "Resumen stock", WS_CHILD | WS_VISIBLE, 665, 480, 160, 30, hwnd,
                  (HMENU)ID_BTN_SUMMARY, NULL, NULL);
    CreateWindowA("STATIC", "Lote: una cantidad por denominacion", WS_CHILD | WS_VISIBLE, 485, 525,
                  340, 20, hwnd, NULL, NULL, NULL);
    g_editBatch = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 485,
                                550, 340, 24, hwnd, (HMENU)ID_EDIT_BATCH, NULL, NULL);
    g_btnBatchAdd = CreateWindowA("BUTTON", "Anadir lote", WS_CHILD | WS_VISIBLE, 485, 585, 160, 30,
                                  hwnd, (HMENU)ID_BTN_BATCH_ADD, NULL, NULL);
    g_btnBatchRemove = CreateWindowA("BUTTON", "Quitar lote", WS_CHILD | WS_VISIBLE, 665, 585, 160,
                                     30, hwnd, (HMENU)ID_BTN_BATCH_REMOVE, NULL, NULL);
    CreateWindowA("STATIC", "Conversion de divisas (destino: moneda cargada)",
                  WS_CHILD | WS_VISIBLE, 20, 650, 435, 20, hwnd, NULL, NULL, NULL);
    CreateWindowA("STATIC", "Origen:", WS_CHILD | WS_VISIBLE, 20, 680, 60, 20, hwnd, NULL, NULL,
                  NULL);
    g_editFxFrom = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 85,
                                 677, 110, 24, hwnd, (HMENU)ID_EDIT_FX_FROM, NULL, NULL);
    CreateWindowA("STATIC", "Centimos:", WS_CHILD | WS_VISIBLE, 205, 680, 70, 20, hwnd, NULL, NULL,
                  NULL);
    g_editFxAmount = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                                   280, 677, 180, 24, hwnd, (HMENU)ID_EDIT_FX_AMOUNT, NULL, NULL);
    g_checkFxStock =
        CreateWindowA("BUTTON", "Usar stock destino", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 485,
                      677, 175, 24, hwnd, (HMENU)ID_CHECK_FX_STOCK, NULL, NULL);
    CreateWindowA("BUTTON", "Convertir", WS_CHILD | WS_VISIBLE, 665, 675, 160, 30, hwnd,
                  (HMENU)ID_BTN_FX, NULL, NULL);
    CreateWindowA("BUTTON", "Historial", WS_CHILD | WS_VISIBLE, 20, 715, 145, 30, hwnd,
                  (HMENU)ID_BTN_HISTORY, NULL, NULL);
    CreateWindowA("BUTTON", "Snapshot", WS_CHILD | WS_VISIBLE, 180, 715, 145, 30, hwnd,
                  (HMENU)ID_BTN_SNAPSHOT, NULL, NULL);
    CreateWindowA("BUTTON", "Restaurar", WS_CHILD | WS_VISIBLE, 340, 715, 145, 30, hwnd,
                  (HMENU)ID_BTN_RESTORE, NULL, NULL);
    CreateWindowA("BUTTON", "Informe", WS_CHILD | WS_VISIBLE, 500, 715, 145, 30, hwnd,
                  (HMENU)ID_BTN_REPORT, NULL, NULL);
    CreateWindowA("BUTTON", "Exportar JSON", WS_CHILD | WS_VISIBLE, 660, 715, 165, 30, hwnd,
                  (HMENU)ID_BTN_JSON, NULL, NULL);
    configurar_modo_stock(1);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
        crear_controles(hwnd);
        if (!cargar_nombres_moneda())
        {
            mostrar_error("Inicio", "No se pudieron leer monedas desde monedas.txt");
        }
        refrescar_combo_monedas();
        break;

    case WM_COMMAND:
    {
        int id = LOWORD(wParam);

        if (id == ID_BTN_CARGAR)
        {
            if (!cargar_moneda_seleccionada())
                mostrar_error("Carga", "No se pudo cargar moneda/stock.");
            return 0;
        }

        if (id == ID_BTN_RECARGAR)
        {
            int idx_prev = (int)SendMessageA(g_comboMoneda, CB_GETCURSEL, 0, 0);
            if (!cargar_nombres_moneda())
            {
                mostrar_error("Recarga", "No se pudieron recargar monedas.");
                return 0;
            }

            liberar_datos_moneda();
            refrescar_combo_monedas();

            if (idx_prev >= 0 && idx_prev < g_monedasCount)
                SendMessageA(g_comboMoneda, CB_SETCURSEL, (WPARAM)idx_prev, 0);

            if (!cargar_moneda_seleccionada())
            {
                mostrar_error("Recarga", "No se pudo recargar moneda/stock.");
                refrescar_lista_stock();
            }
            return 0;
        }

        if (id == ID_BTN_AGREGAR)
        {
            aplicar_cambio_stock(1);
            return 0;
        }

        if (id == ID_BTN_QUITAR)
        {
            aplicar_cambio_stock(0);
            return 0;
        }

        if (id == ID_BTN_HISTORY)
        {
            show_history();
            return 0;
        }
        if (id >= ID_BTN_SNAPSHOT && id <= ID_BTN_JSON)
        {
            run_global_operation(id);
            return 0;
        }
        if (id == ID_BTN_FX)
        {
            convert_currency();
            return 0;
        }
        if (id == ID_BTN_BATCH_ADD || id == ID_BTN_BATCH_REMOVE)
        {
            apply_batch(id == ID_BTN_BATCH_ADD);
            return 0;
        }
        if (id == ID_BTN_SPECIFIC)
        {
            apply_specific();
            return 0;
        }
        if (id == ID_BTN_SUMMARY)
        {
            show_summary();
            return 0;
        }
        if (id == ID_CHECK_REGISTER)
        {
            EnableWindow(g_editPayment,
                         SendMessageA(g_checkRegister, BM_GETCHECK, 0, 0) == BST_CHECKED);
            return 0;
        }

        if (id == ID_BTN_CALCULAR)
        {
            calcular_y_mostrar_cambio();
            return 0;
        }

        if (id == ID_RADIO_LIMITADO || id == ID_RADIO_ILIMITADO)
        {
            int nuevo_limitado = (id == ID_RADIO_LIMITADO) ? 1 : 0;
            if (nuevo_limitado != g_modo_stock_limitado)
            {
                int idx = (int)SendMessageA(g_comboMoneda, CB_GETCURSEL, 0, 0);
                configurar_modo_stock(nuevo_limitado);
                limpiar_resultado_cambio();
                if (idx >= 0 && idx < g_monedasCount)
                    cargar_moneda_seleccionada();
                else
                    refrescar_lista_stock();
            }
            return 0;
        }
        break;
    }

    case WM_DESTROY:
        liberar_datos_moneda();
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
    WNDCLASSA wc = {};
    HWND hwnd;
    MSG msg;

    (void)hPrevInstance;
    (void)lpCmdLine;

    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInstance;
    wc.lpszClassName = "ProgVorazGUI";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);

    if (!RegisterClassA(&wc))
        return 1;

    hwnd = CreateWindowA("ProgVorazGUI", "ProgVoraz - Interfaz Grafica",
                         WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX, CW_USEDEFAULT,
                         CW_USEDEFAULT, 865, 805, NULL, NULL, hInstance, NULL);

    if (hwnd == NULL)
        return 1;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    while (GetMessageA(&msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    return (int)msg.wParam;
}
#else
int main(void)
{
    return 0;
}
#endif
