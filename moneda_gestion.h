#ifndef MONEDA_GESTION_H
#define MONEDA_GESTION_H

#include "bigint.h"

/*
 * Carga las denominaciones de una moneda desde monedas.txt.
 * Devuelve 1 si la moneda existe y los datos son validos; 0 en caso contrario.
 */
int cargar_denominaciones_moneda(const char *nombreMoneda, BigIntArray *resultado);

/*
 * Carga el stock de una moneda desde stock.txt.
 * El valor -1 en archivo se normaliza a 0 en memoria.
 * Devuelve 1 si la moneda existe y los datos son validos; 0 en caso contrario.
 */
int cargar_stock_moneda(const char *nombreMoneda, BigIntArray *resultado);

/*
 * Persiste en stock.txt el vector de stock de la moneda indicada,
 * escribiendo primero en un archivo temporal y reemplazando stock.txt.
 * Devuelve 1 si pudo actualizar; 0 en caso contrario.
 */
int actualizar_stock_moneda(const char *nombreMoneda, const BigIntArray *stock);

/* Valida longitudes, denominaciones positivas y orden descendente estricto. */
int validar_consistencia_moneda(const char *nombreMoneda);

/* Validate loaded arrays: positive descending denominations and canonical stock. */
int validar_vectores_moneda(const BigIntArray *denom, const BigIntArray *stock);

/* Consumo y ajustes de inventario desde el stock persistido con bloqueo. */
int consumir_stock_moneda_transaccional(const char *nombreMoneda, const BigIntArray *consumo,
                                        BigIntArray *stock_actualizado);
int ajustar_stock_moneda_transaccional(const char *nombreMoneda, size_t indice, const BigInt *delta,
                                       int esSuma, BigIntArray *stock_actualizado);

/* Ajuste atomico de todas las denominaciones; conserva el resultado si falla. */
int ajustar_stock_lote_transaccional(const char *nombreMoneda, const BigIntArray *deltas,
                                     int esSuma, BigIntArray *stock_actualizado);

/* Cambio de caja: recibe piezas y entrega otras por el mismo valor
 * dentro de una única transacción. No modifica stock ante errores.
 */
int intercambiar_stock_moneda_transaccional(const char *nombreMoneda, const BigIntArray *recibidas,
                                            const BigIntArray *entregadas,
                                            BigIntArray *stock_actualizado);

/* Restaurar el snapshot validado bajo el mismo bloqueo de las transacciones. */
int restaurar_snapshot_stock_transaccional(const char *rutaSnapshot);

#endif
