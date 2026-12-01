#ifndef PDF_H
#define PDF_H

#include "ims.h"

/* Generates cleanly formatted printable PDF 1.4 documents with valid xref tables. */
bool pdf_export_invoice(const IMSContext *ctx, const Invoice *inv,
                        const char *out_path, char *err, size_t err_sz);

bool pdf_export_receipt(const IMSContext *ctx, const Invoice *inv,
                        const PaymentNode *payment, const char *out_path,
                        char *err, size_t err_sz);

#endif /* PDF_H */

