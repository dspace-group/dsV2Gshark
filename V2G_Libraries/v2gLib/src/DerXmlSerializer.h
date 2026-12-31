/** <!------------------------------------------------------------------------->
 *
 *  @file
 *    DerXmlSerializer.h
 *
 *  @author
 *    Shatruddha Singh Kushwaha, Enphase Energy (contributed to dsV2Gshark)
 *
 *  @brief
 *    XML serialization for ISO 15118-20 Amendment 1 AC DER decoded structs.
 *    The EVerest cbv2g DER decoders use a 2-arg signature (no inline XML),
 *    so we generate XML from the decoded struct after the fact.
 *
 *  @copyright
 *    Copyright 2026, dSPACE SE & Co. KG. All rights reserved.
 *    See LICENSE file
 *
 *<!-------------------------------------------------------------------------->*/
#pragma once

#include <cstddef>
#include <iso20_AC_DER_IEC_Datatypes.h>
#include <iso20_AC_DER_SAE_Datatypes.h>

// Generate XML from a decoded AC_DER_IEC exiDocument.
// Returns 0 on success, non-zero on buffer overflow.
int der_iec_exiDoc_to_xml(const struct iso20_ac_der_iec_exiDocument *doc,
                          char *xmlOut, size_t xmlOut_size);

// Generate XML from a decoded AC_DER_SAE exiDocument.
int der_sae_exiDoc_to_xml(const struct iso20_ac_der_sae_exiDocument *doc,
                          char *xmlOut, size_t xmlOut_size);
