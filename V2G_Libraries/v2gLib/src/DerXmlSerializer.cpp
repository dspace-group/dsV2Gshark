/** <!------------------------------------------------------------------------->
 *
 *  @file
 *    DerXmlSerializer.cpp
 *
 *  @author
 *    Shatruddha Singh Kushwaha, Enphase Energy (contributed to dsV2Gshark)
 *
 *  @brief
 *    XML serialization for ISO 15118-20 Amendment 1 AC DER decoded structs.
 *    Covers all fields in AC_ChargeParameterDiscovery and AC_ChargeLoop
 *    Req/Res for both IEC and SAE annexes.
 *
 *  @copyright
 *    Copyright 2026, dSPACE SE & Co. KG. All rights reserved.
 *    See LICENSE file
 *
 *<!-------------------------------------------------------------------------->*/
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <exi_error_codes.h>
#include "DerXmlSerializer.h"
#include "Utils.h"

// =========================================================================
// Namespace defines (match the existing ISO-20 AC decoder conventions)
// =========================================================================
#define NS_CT  "urn:iso:std:iso:15118:-20:CommonTypes"
#define NS_AC  "urn:iso:std:iso:15118:-20:AC"
#define NS_IEC "urn:iso:std:iso:15118:-20:AC-DER-IEC"
#define NS_SAE "urn:iso:std:iso:15118:-20:AC-DER-SAE"

// =========================================================================
// Core helpers
// =========================================================================
static int xcat(char *buf, size_t bs, const char *s)
{
    size_t cur = strlen(buf), add = strlen(s);
    if (cur + add + 1 > bs) return EXI_ERROR__ARRAY_OUT_OF_BOUNDS;
    strcat(buf, s);
    return 0;
}

static int xprintf(char *buf, size_t bs, const char *fmt, ...)
{
    size_t cur = strlen(buf), rem = bs - cur;
    if (rem < 2) return EXI_ERROR__ARRAY_OUT_OF_BOUNDS;
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf + cur, rem, fmt, ap);
    va_end(ap);
    return (n < 0 || (size_t)n >= rem) ? EXI_ERROR__ARRAY_OUT_OF_BOUNDS : 0;
}

// =========================================================================
// Element open/close helpers
// =========================================================================
#define OPEN(ns, name)   xprintf(x, xs, "<{%s}%s>", ns, name)
#define CLOSE(ns, name)  xprintf(x, xs, "</{%s}%s>", ns, name)
#define SELF_CLOSE(ns, name) xprintf(x, xs, "<{%s}%s/>", ns, name)

// =========================================================================
// RationalNumber serialization (Exponent + Value)
// =========================================================================
static int append_rat(char *x, size_t xs, const char *ns, const char *name,
                      int8_t exp, int16_t val)
{
    int r = OPEN(ns, name);
    r = r ? r : xprintf(x, xs, "<{" NS_CT "}Exponent>%d</{" NS_CT "}Exponent>", exp);
    r = r ? r : xprintf(x, xs, "<{" NS_CT "}Value>%d</{" NS_CT "}Value>", val);
    return r ? r : CLOSE(ns, name);
}

// Macro for required RationalNumber
#define RAT(ns, name, s) append_rat(x, xs, ns, name, (s).Exponent, (s).Value)

// Macro for optional RationalNumber (with _isUsed flag)
#define RAT_OPT(ns, name, s, used) ((used) ? append_rat(x, xs, ns, name, (s).Exponent, (s).Value) : 0)

// =========================================================================
// Enum-to-string functions
// =========================================================================
static const char* responseCode_str(int v) {
    static const char* t[] = {
        "OK", "OK_CertificateExpiresSoon", "OK_NewSessionEstablished",
        "OK_OldSessionJoined", "OK_PowerToleranceConfirmed",
        "WARNING_AuthorizationSelectionInvalid", "WARNING_CertificateExpired",
        "WARNING_CertificateNotYetValid", "WARNING_CertificateRevoked",
        "WARNING_CertificateValidationError", "WARNING_ChallengeInvalid",
        "WARNING_EIMAuthorizationFailure", "WARNING_eMSPUnknown",
        "WARNING_EVPowerProfileViolation", "WARNING_GeneralPnCAuthorizationError",
        "WARNING_NoCertificateAvailable", "WARNING_NoContractMatchingPCIDFound",
        "WARNING_PowerToleranceNotConfirmed", "WARNING_ScheduleRenegotiationFailed",
        "WARNING_StandbyNotAllowed", "WARNING_WPT",
        "FAILED", "FAILED_AssociationError", "FAILED_ContactorError",
        "FAILED_EVPowerProfileInvalid", "FAILED_EVPowerProfileViolation",
        "FAILED_MeteringSignatureNotValid", "FAILED_NoEnergyTransferServiceSelected",
        "FAILED_NoServiceRenegotiationSupported", "FAILED_PauseNotAllowed",
        "FAILED_PowerDeliveryNotApplied", "FAILED_PowerToleranceNotConfirmed",
        "FAILED_ScheduleRenegotiation", "FAILED_ScheduleSelectionInvalid",
        "FAILED_SequenceError", "FAILED_ServiceIDInvalid",
        "FAILED_ServiceSelectionInvalid", "FAILED_SignatureError",
        "FAILED_UnknownSession", "FAILED_WrongChargeParameter"
    };
    return (v >= 0 && v < 40) ? t[v] : "Unknown";
}

static const char* processing_str(int v) {
    static const char* t[] = {"Finished", "Ongoing", "Ongoing_WaitingForCustomerInteraction"};
    return (v >= 0 && v < 3) ? t[v] : "Unknown";
}

static const char* evseNotification_str(int v) {
    static const char* t[] = {"Pause", "ExitStandby", "Terminate",
        "ScheduleRenegotiation", "ServiceRenegotiation", "MeteringConfirmation"};
    return (v >= 0 && v < 6) ? t[v] : "Unknown";
}

static const char* derUnit_str(int v) {
    static const char* t[] = {"V", "Hz", "W", "s", "var",
        "PercentageEVMaximumConfiguredActivePower",
        "PercentageEVMaximumConfiguredReactivePower",
        "PercentageEVMaximumConfiguredApparentPower",
        "PercentageEVMaximumAvailableActivePower",
        "PercentageEVMaximumAvailableReactivePower", "PercentageV"};
    return (v >= 0 && v < 11) ? t[v] : "Unknown";
}

static const char* powerRef_str(int v) {
    return v == 0 ? "MaximumActivePower" : v == 1 ? "MomentaryPower" : "Unknown";
}

static const char* pfExcitation_str(int v) {
    return v == 0 ? "OverExcited" : v == 1 ? "UnderExcited" : "Unknown";
}

static const char* normalCat_str(int v) {
    return v == 0 ? "CategoryA" : v == 1 ? "CategoryB" : "Unknown";
}

static const char* abnormalCat_str(int v) {
    static const char* t[] = {"CategoryI", "CategoryII", "CategoryIII"};
    return (v >= 0 && v < 3) ? t[v] : "Unknown";
}

static const char* opState_str(int v) {
    return v == 0 ? "On" : v == 1 ? "Off" : "Unknown";
}

static const char* connStatus_str(int v) {
    return v == 0 ? "Disconnected" : v == 1 ? "Connected" : "Unknown";
}

static const char* opMode_str(int v) {
    return v == 0 ? "GridFollowing" : v == 1 ? "GridForming" : "Unknown";
}

static const char* gridConn_str(int v) {
    return v == 0 ? "GridConnected" : v == 1 ? "GridIslanded" : "Unknown";
}

// =========================================================================
// String enum element
// =========================================================================
#define ENUM_ELEM(ns, name, func, val) xprintf(x, xs, "<{%s}%s>%s</{%s}%s>", ns, name, func(val), ns, name)
#define UINT_ELEM(ns, name, val) xprintf(x, xs, "<{%s}%s>%u</{%s}%s>", ns, name, (unsigned)(val), ns, name)
#define INT_ELEM(ns, name, val) xprintf(x, xs, "<{%s}%s>%d</{%s}%s>", ns, name, (int)(val), ns, name)
#define U64_ELEM(ns, name, val) xprintf(x, xs, "<{%s}%s>%llu</{%s}%s>", ns, name, (unsigned long long)(val), ns, name)
#define BOOL_ELEM(ns, name, val) xprintf(x, xs, "<{%s}%s>%s</{%s}%s>", ns, name, (val) ? "true" : "false", ns, name)
#define STR_ELEM(ns, name, chars, len) do { \
    r = r ? r : OPEN(ns, name); \
    if (!r) { size_t _c = strlen(x); size_t _l = (len); \
        if (_c + _l + 1 > xs) r = EXI_ERROR__ARRAY_OUT_OF_BOUNDS; \
        else { memcpy(x + _c, chars, _l); x[_c + _l] = 0; } } \
    r = r ? r : CLOSE(ns, name); \
} while(0)

// =========================================================================
// SessionID (8-byte hex)
// =========================================================================
static int append_session_id(char *x, size_t xs, const uint8_t *bytes, uint16_t len)
{
    int r = xcat(x, xs, "<{" NS_CT "}SessionID>");
    for (uint16_t i = 0; !r && i < len && i < 8; i++)
        r = xprintf(x, xs, "%02X", bytes[i]);
    return r ? r : xcat(x, xs, "</{" NS_CT "}SessionID>");
}

// =========================================================================
// SAE Header
// =========================================================================
static int append_header_sae(char *x, size_t xs,
                             const struct iso20_ac_der_sae_MessageHeaderType *h)
{
    int r = xcat(x, xs, "<{" NS_CT "}Header>");
    r = r ? r : append_session_id(x, xs, h->SessionID.bytes, h->SessionID.bytesLen);
    r = r ? r : U64_ELEM(NS_CT, "TimeStamp", h->TimeStamp);
    return r ? r : xcat(x, xs, "</{" NS_CT "}Header>");
}

// =========================================================================
// IEC Header
// =========================================================================
static int append_header_iec(char *x, size_t xs,
                             const struct iso20_ac_der_iec_MessageHeaderType *h)
{
    int r = xcat(x, xs, "<{" NS_CT "}Header>");
    r = r ? r : append_session_id(x, xs, h->SessionID.bytes, h->SessionID.bytesLen);
    r = r ? r : U64_ELEM(NS_CT, "TimeStamp", h->TimeStamp);
    return r ? r : xcat(x, xs, "</{" NS_CT "}Header>");
}

// =========================================================================
// EVSEStatus
// =========================================================================
static int append_evse_status(char *x, size_t xs,
    const struct iso20_ac_der_sae_EVSEStatusType *s)
{
    int r = OPEN(NS_CT, "EVSEStatus");
    r = r ? r : UINT_ELEM(NS_CT, "NotificationMaxDelay", s->NotificationMaxDelay);
    r = r ? r : ENUM_ELEM(NS_CT, "EVSENotification", evseNotification_str, s->EVSENotification);
    return r ? r : CLOSE(NS_CT, "EVSEStatus");
}

// =========================================================================
// MeterInfo
// =========================================================================
static int append_meter_info(char *x, size_t xs,
    const struct iso20_ac_der_sae_MeterInfoType *m)
{
    int r = OPEN(NS_CT, "MeterInfo");
    STR_ELEM(NS_CT, "MeterID", m->MeterID.characters, m->MeterID.charactersLen);
    r = r ? r : U64_ELEM(NS_CT, "ChargedEnergyReadingWh", m->ChargedEnergyReadingWh);
    if (!r && m->BPT_DischargedEnergyReadingWh_isUsed)
        r = U64_ELEM(NS_CT, "BPT_DischargedEnergyReadingWh", m->BPT_DischargedEnergyReadingWh);
    if (!r && m->CapacitiveEnergyReadingVARh_isUsed)
        r = U64_ELEM(NS_CT, "CapacitiveEnergyReadingVARh", m->CapacitiveEnergyReadingVARh);
    if (!r && m->BPT_InductiveEnergyReadingVARh_isUsed)
        r = U64_ELEM(NS_CT, "BPT_InductiveEnergyReadingVARh", m->BPT_InductiveEnergyReadingVARh);
    if (!r && m->MeterStatus_isUsed)
        r = INT_ELEM(NS_CT, "MeterStatus", m->MeterStatus);
    if (!r && m->MeterTimestamp_isUsed)
        r = U64_ELEM(NS_CT, "MeterTimestamp", m->MeterTimestamp);
    return r ? r : CLOSE(NS_CT, "MeterInfo");
}

// =========================================================================
// DERCurve (CurveDataPoints with DataTuples)
// =========================================================================
static int append_curve_data_points(char *x, size_t xs, const char *ns, const char *name,
    const struct iso20_ac_der_sae_CurveDataPointsListType *pts)
{
    int r = OPEN(ns, name);
    for (uint16_t i = 0; !r && i < pts->CurveDataPoint.arrayLen; i++) {
        const auto *dp = &pts->CurveDataPoint.array[i];
        r = r ? r : OPEN(ns, "CurveDataPoint");
        r = r ? r : RAT(ns, "xValue", dp->xValue);
        r = r ? r : RAT(ns, "yValue", dp->yValue);
        r = r ? r : CLOSE(ns, "CurveDataPoint");
    }
    return r ? r : CLOSE(ns, name);
}

static int append_der_curve(char *x, size_t xs, const char *ns, const char *name,
    const struct iso20_ac_der_sae_DERCurveType *c)
{
    int r = OPEN(ns, name);
    r = r ? r : BOOL_ELEM(ns, "Enable", c->Enable);
    if (!r && c->Priority_isUsed)
        r = UINT_ELEM(ns, "Priority", c->Priority);
    r = r ? r : ENUM_ELEM(ns, "xUnit", derUnit_str, c->xUnit);
    r = r ? r : ENUM_ELEM(ns, "yUnit", derUnit_str, c->yUnit);
    r = r ? r : append_curve_data_points(x, xs, ns, "CurveDataPoints", &c->CurveDataPoints);
    if (!r && c->CurveDataPoints_L2_isUsed)
        r = append_curve_data_points(x, xs, ns, "CurveDataPoints_L2", &c->CurveDataPoints_L2);
    if (!r && c->CurveDataPoints_L3_isUsed)
        r = append_curve_data_points(x, xs, ns, "CurveDataPoints_L3", &c->CurveDataPoints_L3);
    return r ? r : CLOSE(ns, name);
}

// =========================================================================
// DER Control sub-types (SAE)
// =========================================================================

// VoltageTrip
static int append_voltage_trip(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_VoltageTripType *v)
{
    int r = OPEN(ns, "VoltageTrip");
    r = r ? r : append_der_curve(x, xs, ns, "OverVoltageMustTripCurve", &v->OverVoltageMustTripCurve);
    r = r ? r : append_der_curve(x, xs, ns, "UnderVoltageMustTripCurve", &v->UnderVoltageMustTripCurve);
    if (!r && v->OverVoltageMomentaryCessationTripCurve_isUsed)
        r = append_der_curve(x, xs, ns, "OverVoltageMomentaryCessationTripCurve", &v->OverVoltageMomentaryCessationTripCurve);
    if (!r && v->UnderVoltageMomentaryCessationTripCurve_isUsed)
        r = append_der_curve(x, xs, ns, "UnderVoltageMomentaryCessationTripCurve", &v->UnderVoltageMomentaryCessationTripCurve);
    if (!r && v->OverVoltageMayTripCurve_isUsed)
        r = append_der_curve(x, xs, ns, "OverVoltageMayTripCurve", &v->OverVoltageMayTripCurve);
    if (!r && v->UnderVoltageMayTripCurve_isUsed)
        r = append_der_curve(x, xs, ns, "UnderVoltageMayTripCurve", &v->UnderVoltageMayTripCurve);
    return r ? r : CLOSE(ns, "VoltageTrip");
}

// FrequencyTrip
static int append_frequency_trip(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_FrequencyTripType *f)
{
    int r = OPEN(ns, "FrequencyTrip");
    r = r ? r : append_der_curve(x, xs, ns, "OverFrequencyMustTripCurve", &f->OverFrequencyMustTripCurve);
    r = r ? r : append_der_curve(x, xs, ns, "UnderFrequencyMustTripCurve", &f->UnderFrequencyMustTripCurve);
    if (!r && f->OverFrequencyMayTripCurve_isUsed)
        r = append_der_curve(x, xs, ns, "OverFrequencyMayTripCurve", &f->OverFrequencyMayTripCurve);
    if (!r && f->UnderFrequencyMayTripCurve_isUsed)
        r = append_der_curve(x, xs, ns, "UnderFrequencyMayTripCurve", &f->UnderFrequencyMayTripCurve);
    return r ? r : CLOSE(ns, "FrequencyTrip");
}

// EnterService (CPD Res version — all required)
static int append_enter_service_cpd(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_EnterServiceCPDResType *e)
{
    int r = OPEN(ns, "EnterServiceCPDRes");
    r = r ? r : BOOL_ELEM(ns, "PermitService", e->PermitService);
    r = r ? r : RAT(ns, "EnterServiceVoltageHigh", e->EnterServiceVoltageHigh);
    r = r ? r : RAT(ns, "EnterServiceVoltageLow", e->EnterServiceVoltageLow);
    r = r ? r : RAT(ns, "EnterServiceFrequencyHigh", e->EnterServiceFrequencyHigh);
    r = r ? r : RAT(ns, "EnterServiceFrequencyLow", e->EnterServiceFrequencyLow);
    if (!r && e->EnterServiceDelay_isUsed)
        r = RAT(ns, "EnterServiceDelay", e->EnterServiceDelay);
    if (!r && e->EnterServiceRandomizedDelay_isUsed)
        r = RAT(ns, "EnterServiceRandomizedDelay", e->EnterServiceRandomizedDelay);
    if (!r && e->EnterServiceRampTime_isUsed)
        r = RAT(ns, "EnterServiceRampTime", e->EnterServiceRampTime);
    return r ? r : CLOSE(ns, "EnterServiceCPDRes");
}

// EnterService (CL Res version — PermitService required, rest optional)
static int append_enter_service_cl(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_EnterServiceCLResType *e)
{
    int r = OPEN(ns, "EnterServiceCLRes");
    r = r ? r : BOOL_ELEM(ns, "PermitService", e->PermitService);
    if (!r && e->EnterServiceVoltageHigh_isUsed)
        r = RAT(ns, "EnterServiceVoltageHigh", e->EnterServiceVoltageHigh);
    if (!r && e->EnterServiceVoltageLow_isUsed)
        r = RAT(ns, "EnterServiceVoltageLow", e->EnterServiceVoltageLow);
    if (!r && e->EnterServiceFrequencyHigh_isUsed)
        r = RAT(ns, "EnterServiceFrequencyHigh", e->EnterServiceFrequencyHigh);
    if (!r && e->EnterServiceFrequencyLow_isUsed)
        r = RAT(ns, "EnterServiceFrequencyLow", e->EnterServiceFrequencyLow);
    if (!r && e->EnterServiceDelay_isUsed)
        r = RAT(ns, "EnterServiceDelay", e->EnterServiceDelay);
    if (!r && e->EnterServiceRandomizedDelay_isUsed)
        r = RAT(ns, "EnterServiceRandomizedDelay", e->EnterServiceRandomizedDelay);
    if (!r && e->EnterServiceRampTime_isUsed)
        r = RAT(ns, "EnterServiceRampTime", e->EnterServiceRampTime);
    return r ? r : CLOSE(ns, "EnterServiceCLRes");
}

// ConstantPowerFactor
static int append_const_pf(char *x, size_t xs, const char *ns, const char *name,
    const struct iso20_ac_der_sae_ConstantPowerFactorType *c)
{
    int r = OPEN(ns, name);
    r = r ? r : BOOL_ELEM(ns, "Enable", c->Enable);
    if (!r && c->Priority_isUsed) r = UINT_ELEM(ns, "Priority", c->Priority);
    r = r ? r : RAT(ns, "PowerFactorValue", c->PowerFactorValue);
    r = r ? r : RAT_OPT(ns, "PowerFactorValue_L2", c->PowerFactorValue_L2, c->PowerFactorValue_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "PowerFactorValue_L3", c->PowerFactorValue_L3, c->PowerFactorValue_L3_isUsed);
    r = r ? r : ENUM_ELEM(ns, "PowerFactorExcitation", pfExcitation_str, c->PowerFactorExcitation);
    return r ? r : CLOSE(ns, name);
}

// Helper: serialize a DERCurve-like struct (VoltVar, WattVar, VoltWatt all have same layout)
#define APPEND_CURVE_LIKE(ns, name, c) do { \
    r = r ? r : OPEN(ns, name); \
    r = r ? r : BOOL_ELEM(ns, "Enable", (c)->Enable); \
    if (!r && (c)->Priority_isUsed) r = UINT_ELEM(ns, "Priority", (c)->Priority); \
    r = r ? r : ENUM_ELEM(ns, "xUnit", derUnit_str, (c)->xUnit); \
    r = r ? r : ENUM_ELEM(ns, "yUnit", derUnit_str, (c)->yUnit); \
    r = r ? r : append_curve_data_points(x, xs, ns, "CurveDataPoints", &(c)->CurveDataPoints); \
    if (!r && (c)->CurveDataPoints_L2_isUsed) \
        r = append_curve_data_points(x, xs, ns, "CurveDataPoints_L2", &(c)->CurveDataPoints_L2); \
    if (!r && (c)->CurveDataPoints_L3_isUsed) \
        r = append_curve_data_points(x, xs, ns, "CurveDataPoints_L3", &(c)->CurveDataPoints_L3); \
    r = r ? r : CLOSE(ns, name); \
} while(0)

// VoltVar (DERCurve-like)
static int append_volt_var(char *x, size_t xs, const char *ns, const char *name,
    const struct iso20_ac_der_sae_VoltVarType *v)
{
    int r = 0; APPEND_CURVE_LIKE(ns, name, v); return r;
}

// WattVar (DERCurve-like)
static int append_watt_var(char *x, size_t xs, const char *ns, const char *name,
    const struct iso20_ac_der_sae_WattVarType *w)
{
    int r = 0; APPEND_CURVE_LIKE(ns, name, w); return r;
}

// VoltWatt (DERCurve-like)
static int append_volt_watt(char *x, size_t xs, const char *ns, const char *name,
    const struct iso20_ac_der_sae_VoltWattType *v)
{
    int r = 0; APPEND_CURVE_LIKE(ns, name, v); return r;
}

// ConstantVar
static int append_const_var(char *x, size_t xs, const char *ns, const char *name,
    const struct iso20_ac_der_sae_ConstantVarType *c)
{
    int r = OPEN(ns, name);
    r = r ? r : BOOL_ELEM(ns, "Enable", c->Enable);
    if (!r && c->Priority_isUsed) r = UINT_ELEM(ns, "Priority", c->Priority);
    r = r ? r : RAT(ns, "VarSetpoint", c->VarSetpoint);
    r = r ? r : RAT_OPT(ns, "VarSetpoint_L2", c->VarSetpoint_L2, c->VarSetpoint_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "VarSetpoint_L3", c->VarSetpoint_L3, c->VarSetpoint_L3_isUsed);
    r = r ? r : ENUM_ELEM(ns, "Unit", derUnit_str, c->Unit);
    return r ? r : CLOSE(ns, name);
}

// FrequencyDroopSettings helper
static int append_freq_droop_settings(char *x, size_t xs, const char *ns, const char *name,
    const struct iso20_ac_der_sae_FrequencyDroopSettingsType *s)
{
    int r = OPEN(ns, name);
    r = r ? r : RAT(ns, "db", s->db);
    r = r ? r : RAT(ns, "DroopFactor", s->DroopFactor);
    r = r ? r : RAT_OPT(ns, "DroopFactor_L2", s->DroopFactor_L2, s->DroopFactor_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "DroopFactor_L3", s->DroopFactor_L3, s->DroopFactor_L3_isUsed);
    r = r ? r : ENUM_ELEM(ns, "PowerReference", powerRef_str, s->PowerReference);
    if (!r && s->PowerReference_L2_isUsed) r = ENUM_ELEM(ns, "PowerReference_L2", powerRef_str, s->PowerReference_L2);
    if (!r && s->PowerReference_L3_isUsed) r = ENUM_ELEM(ns, "PowerReference_L3", powerRef_str, s->PowerReference_L3);
    r = r ? r : RAT(ns, "OpenLoopResponseTime", s->OpenLoopResponseTime);
    return r ? r : CLOSE(ns, name);
}

// FrequencyDroop
static int append_freq_droop(char *x, size_t xs, const char *ns, const char *name,
    const struct iso20_ac_der_sae_FrequencyDroopType *f)
{
    int r = OPEN(ns, name);
    r = r ? r : BOOL_ELEM(ns, "Enable", f->Enable);
    if (!r && f->Priority_isUsed) r = UINT_ELEM(ns, "Priority", f->Priority);
    if (!r && f->OverFrequencyDroop_isUsed)
        r = append_freq_droop_settings(x, xs, ns, "OverFrequencyDroop", &f->OverFrequencyDroop);
    if (!r && f->UnderFrequencyDroop_isUsed)
        r = append_freq_droop_settings(x, xs, ns, "UnderFrequencyDroop", &f->UnderFrequencyDroop);
    return r ? r : CLOSE(ns, name);
}

// ConstantWatt
static int append_const_watt(char *x, size_t xs, const char *ns, const char *name,
    const struct iso20_ac_der_sae_ConstantWattType *c)
{
    int r = OPEN(ns, name);
    r = r ? r : BOOL_ELEM(ns, "Enable", c->Enable);
    if (!r && c->Priority_isUsed) r = UINT_ELEM(ns, "Priority", c->Priority);
    r = r ? r : RAT(ns, "WattSetpoint", c->WattSetpoint);
    r = r ? r : RAT_OPT(ns, "WattSetpoint_L2", c->WattSetpoint_L2, c->WattSetpoint_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "WattSetpoint_L3", c->WattSetpoint_L3, c->WattSetpoint_L3_isUsed);
    r = r ? r : ENUM_ELEM(ns, "Unit", derUnit_str, c->Unit);
    return r ? r : CLOSE(ns, name);
}

// LimitMaxDischargePower
static int append_limit_max_discharge(char *x, size_t xs, const char *ns, const char *name,
    const struct iso20_ac_der_sae_LimitMaxDischargePowerType *l)
{
    int r = OPEN(ns, name);
    r = r ? r : BOOL_ELEM(ns, "Enable", l->Enable);
    if (!r && l->Priority_isUsed) r = UINT_ELEM(ns, "Priority", l->Priority);
    r = r ? r : UINT_ELEM(ns, "PercentageValue", l->PercentageValue);
    if (!r && l->PercentageValue_L2_isUsed) r = UINT_ELEM(ns, "PercentageValue_L2", l->PercentageValue_L2);
    if (!r && l->PercentageValue_L3_isUsed) r = UINT_ELEM(ns, "PercentageValue_L3", l->PercentageValue_L3);
    r = r ? r : RAT(ns, "OpenLoopResponseTime", l->OpenLoopResponseTime);
    return r ? r : CLOSE(ns, name);
}

// ReactivePowerSupport (CPD Res — all required)
static int append_reactive_support_cpd(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_ReactivePowerSupportCPDResType *rp)
{
    int r = OPEN(ns, "ReactivePowerSupportCPDRes");
    r = r ? r : append_const_pf(x, xs, ns, "ConstantPowerFactor", &rp->ConstantPowerFactor);
    r = r ? r : append_volt_var(x, xs, ns, "VoltVar", &rp->VoltVar);
    r = r ? r : append_watt_var(x, xs, ns, "WattVar", &rp->WattVar);
    r = r ? r : append_const_var(x, xs, ns, "ConstantVar", &rp->ConstantVar);
    return r ? r : CLOSE(ns, "ReactivePowerSupportCPDRes");
}

// ActivePowerSupport (CPD Res — all required)
static int append_active_support_cpd(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_ActivePowerSupportCPDResType *ap)
{
    int r = OPEN(ns, "ActivePowerSupportCPDRes");
    r = r ? r : append_freq_droop(x, xs, ns, "FrequencyDroop", &ap->FrequencyDroop);
    r = r ? r : append_volt_watt(x, xs, ns, "VoltWatt", &ap->VoltWatt);
    r = r ? r : append_const_watt(x, xs, ns, "ConstantWatt", &ap->ConstantWatt);
    r = r ? r : append_limit_max_discharge(x, xs, ns, "LimitMaxDischargePower", &ap->LimitMaxDischargePower);
    return r ? r : CLOSE(ns, "ActivePowerSupportCPDRes");
}

// DERControlCPDRes (top-level control in CPD Response)
static int append_der_control_cpd_res(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_DERControlCPDResType *dc)
{
    int r = OPEN(ns, "DERControlCPDRes");
    r = r ? r : append_voltage_trip(x, xs, ns, &dc->VoltageTrip);
    r = r ? r : append_frequency_trip(x, xs, ns, &dc->FrequencyTrip);
    r = r ? r : append_enter_service_cpd(x, xs, ns, &dc->EnterServiceCPDRes);
    r = r ? r : append_reactive_support_cpd(x, xs, ns, &dc->ReactivePowerSupportCPDRes);
    r = r ? r : append_active_support_cpd(x, xs, ns, &dc->ActivePowerSupportCPDRes);
    return r ? r : CLOSE(ns, "DERControlCPDRes");
}

// ReactivePowerSupport (CL Res — all optional)
static int append_reactive_support_cl(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_ReactivePowerSupportCLResType *rp)
{
    int r = OPEN(ns, "ReactivePowerSupportCLRes");
    if (!r && rp->ConstantPowerFactor_isUsed)
        r = append_const_pf(x, xs, ns, "ConstantPowerFactor", &rp->ConstantPowerFactor);
    if (!r && rp->VoltVar_isUsed)
        r = append_volt_var(x, xs, ns, "VoltVar", &rp->VoltVar);
    if (!r && rp->WattVar_isUsed)
        r = append_watt_var(x, xs, ns, "WattVar", &rp->WattVar);
    if (!r && rp->ConstantVar_isUsed)
        r = append_const_var(x, xs, ns, "ConstantVar", &rp->ConstantVar);
    return r ? r : CLOSE(ns, "ReactivePowerSupportCLRes");
}

// ActivePowerSupport (CL Res — all optional)
static int append_active_support_cl(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_ActivePowerSupportCLResType *ap)
{
    int r = OPEN(ns, "ActivePowerSupportCLRes");
    if (!r && ap->FrequencyDroop_isUsed)
        r = append_freq_droop(x, xs, ns, "FrequencyDroop", &ap->FrequencyDroop);
    if (!r && ap->VoltWatt_isUsed)
        r = append_volt_watt(x, xs, ns, "VoltWatt", &ap->VoltWatt);
    if (!r && ap->ConstantWatt_isUsed)
        r = append_const_watt(x, xs, ns, "ConstantWatt", &ap->ConstantWatt);
    if (!r && ap->LimitMaxDischargePower_isUsed)
        r = append_limit_max_discharge(x, xs, ns, "LimitMaxDischargePower", &ap->LimitMaxDischargePower);
    return r ? r : CLOSE(ns, "ActivePowerSupportCLRes");
}

// DERControlCLRes
static int append_der_control_cl_res(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_DERControlCLResType *dc)
{
    int r = OPEN(ns, "DERControlCLRes");
    if (!r && dc->VoltageTrip_isUsed)
        r = append_voltage_trip(x, xs, ns, &dc->VoltageTrip);
    if (!r && dc->FrequencyTrip_isUsed)
        r = append_frequency_trip(x, xs, ns, &dc->FrequencyTrip);
    r = r ? r : append_enter_service_cl(x, xs, ns, &dc->EnterServiceCLRes);
    if (!r && dc->ReactivePowerSupportCLRes_isUsed)
        r = append_reactive_support_cl(x, xs, ns, &dc->ReactivePowerSupportCLRes);
    if (!r && dc->ActivePowerSupportCLRes_isUsed)
        r = append_active_support_cl(x, xs, ns, &dc->ActivePowerSupportCLRes);
    return r ? r : CLOSE(ns, "DERControlCLRes");
}

// =========================================================================
// EVSE Reactive Power Limits
// =========================================================================
static int append_evse_reactive_limits(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_EVSEReactivePowerLimitsType *l)
{
    int r = OPEN(ns, "EVSEReactivePowerLimits");
    r = r ? r : RAT(ns, "EVSEMaximumVarAbsorptionDuringCharging", l->EVSEMaximumVarAbsorptionDuringCharging);
    r = r ? r : RAT_OPT(ns, "EVSEMaximumVarAbsorptionDuringCharging_L2", l->EVSEMaximumVarAbsorptionDuringCharging_L2, l->EVSEMaximumVarAbsorptionDuringCharging_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVSEMaximumVarAbsorptionDuringCharging_L3", l->EVSEMaximumVarAbsorptionDuringCharging_L3, l->EVSEMaximumVarAbsorptionDuringCharging_L3_isUsed);
    r = r ? r : RAT(ns, "EVSEMaximumVarInjectionDuringCharging", l->EVSEMaximumVarInjectionDuringCharging);
    r = r ? r : RAT_OPT(ns, "EVSEMaximumVarInjectionDuringCharging_L2", l->EVSEMaximumVarInjectionDuringCharging_L2, l->EVSEMaximumVarInjectionDuringCharging_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVSEMaximumVarInjectionDuringCharging_L3", l->EVSEMaximumVarInjectionDuringCharging_L3, l->EVSEMaximumVarInjectionDuringCharging_L3_isUsed);
    r = r ? r : RAT(ns, "EVSEMaximumVarAbsorptionDuringDischarging", l->EVSEMaximumVarAbsorptionDuringDischarging);
    r = r ? r : RAT_OPT(ns, "EVSEMaximumVarAbsorptionDuringDischarging_L2", l->EVSEMaximumVarAbsorptionDuringDischarging_L2, l->EVSEMaximumVarAbsorptionDuringDischarging_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVSEMaximumVarAbsorptionDuringDischarging_L3", l->EVSEMaximumVarAbsorptionDuringDischarging_L3, l->EVSEMaximumVarAbsorptionDuringDischarging_L3_isUsed);
    r = r ? r : RAT(ns, "EVSEMaximumVarInjectionDuringDischarging", l->EVSEMaximumVarInjectionDuringDischarging);
    r = r ? r : RAT_OPT(ns, "EVSEMaximumVarInjectionDuringDischarging_L2", l->EVSEMaximumVarInjectionDuringDischarging_L2, l->EVSEMaximumVarInjectionDuringDischarging_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVSEMaximumVarInjectionDuringDischarging_L3", l->EVSEMaximumVarInjectionDuringDischarging_L3, l->EVSEMaximumVarInjectionDuringDischarging_L3_isUsed);
    return r ? r : CLOSE(ns, "EVSEReactivePowerLimits");
}

// =========================================================================
// Grid Limits
// =========================================================================
static int append_grid_limits(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_GridLimitsType *g)
{
    int r = OPEN(ns, "GridLimits");
    r = r ? r : RAT(ns, "GridNominalFrequency", g->GridNominalFrequency);
    r = r ? r : RAT(ns, "GridNominalVoltage", g->GridNominalVoltage);
    r = r ? r : RAT(ns, "GridNominalVoltageOffset", g->GridNominalVoltageOffset);
    r = r ? r : RAT_OPT(ns, "GridMinFrequency", g->GridMinFrequency, g->GridMinFrequency_isUsed);
    r = r ? r : RAT_OPT(ns, "GridMaxFrequency", g->GridMaxFrequency, g->GridMaxFrequency_isUsed);
    r = r ? r : RAT(ns, "GridMaximumVoltage", g->GridMaximumVoltage);
    r = r ? r : RAT(ns, "GridMinimumVoltage", g->GridMinimumVoltage);
    return r ? r : CLOSE(ns, "GridLimits");
}

// =========================================================================
// EV power limit helpers (Apparent, Reactive, Excitation)
// =========================================================================
static int append_ev_apparent_limits(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_EVApparentPowerLimitsType *a)
{
    int r = OPEN(ns, "EVApparentPowerLimits");
    r = r ? r : RAT(ns, "EVMaximumApparentPowerDuringChargingAndVarAbsorption", a->EVMaximumApparentPowerDuringChargingAndVarAbsorption);
    r = r ? r : RAT_OPT(ns, "EVMaximumApparentPowerDuringChargingAndVarAbsorption_L2", a->EVMaximumApparentPowerDuringChargingAndVarAbsorption_L2, a->EVMaximumApparentPowerDuringChargingAndVarAbsorption_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVMaximumApparentPowerDuringChargingAndVarAbsorption_L3", a->EVMaximumApparentPowerDuringChargingAndVarAbsorption_L3, a->EVMaximumApparentPowerDuringChargingAndVarAbsorption_L3_isUsed);
    r = r ? r : RAT(ns, "EVMaximumApparentPowerDuringChargingAndVarInjection", a->EVMaximumApparentPowerDuringChargingAndVarInjection);
    r = r ? r : RAT_OPT(ns, "EVMaximumApparentPowerDuringChargingAndVarInjection_L2", a->EVMaximumApparentPowerDuringChargingAndVarInjection_L2, a->EVMaximumApparentPowerDuringChargingAndVarInjection_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVMaximumApparentPowerDuringChargingAndVarInjection_L3", a->EVMaximumApparentPowerDuringChargingAndVarInjection_L3, a->EVMaximumApparentPowerDuringChargingAndVarInjection_L3_isUsed);
    r = r ? r : RAT(ns, "EVMaximumApparentPowerDuringDischargingAndVarAbsorption", a->EVMaximumApparentPowerDuringDischargingAndVarAbsorption);
    r = r ? r : RAT_OPT(ns, "EVMaximumApparentPowerDuringDischargingAndVarAbsorption_L2", a->EVMaximumApparentPowerDuringDischargingAndVarAbsorption_L2, a->EVMaximumApparentPowerDuringDischargingAndVarAbsorption_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVMaximumApparentPowerDuringDischargingAndVarAbsorption_L3", a->EVMaximumApparentPowerDuringDischargingAndVarAbsorption_L3, a->EVMaximumApparentPowerDuringDischargingAndVarAbsorption_L3_isUsed);
    r = r ? r : RAT(ns, "EVMaximumApparentPowerDuringDischargingAndVarInjection", a->EVMaximumApparentPowerDuringDischargingAndVarInjection);
    r = r ? r : RAT_OPT(ns, "EVMaximumApparentPowerDuringDischargingAndVarInjection_L2", a->EVMaximumApparentPowerDuringDischargingAndVarInjection_L2, a->EVMaximumApparentPowerDuringDischargingAndVarInjection_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVMaximumApparentPowerDuringDischargingAndVarInjection_L3", a->EVMaximumApparentPowerDuringDischargingAndVarInjection_L3, a->EVMaximumApparentPowerDuringDischargingAndVarInjection_L3_isUsed);
    return r ? r : CLOSE(ns, "EVApparentPowerLimits");
}

static int append_ev_reactive_limits(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_EVReactivePowerLimitsType *rp)
{
    int r = OPEN(ns, "EVReactivePowerLimits");
    r = r ? r : RAT(ns, "EVMaximumVarAbsorptionDuringCharging", rp->EVMaximumVarAbsorptionDuringCharging);
    r = r ? r : RAT_OPT(ns, "EVMaximumVarAbsorptionDuringCharging_L2", rp->EVMaximumVarAbsorptionDuringCharging_L2, rp->EVMaximumVarAbsorptionDuringCharging_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVMaximumVarAbsorptionDuringCharging_L3", rp->EVMaximumVarAbsorptionDuringCharging_L3, rp->EVMaximumVarAbsorptionDuringCharging_L3_isUsed);
    if (!r && rp->EVMinimumVarAbsorptionDuringCharging_isUsed) r = RAT(ns, "EVMinimumVarAbsorptionDuringCharging", rp->EVMinimumVarAbsorptionDuringCharging);
    r = r ? r : RAT(ns, "EVMaximumVarInjectionDuringCharging", rp->EVMaximumVarInjectionDuringCharging);
    r = r ? r : RAT_OPT(ns, "EVMaximumVarInjectionDuringCharging_L2", rp->EVMaximumVarInjectionDuringCharging_L2, rp->EVMaximumVarInjectionDuringCharging_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVMaximumVarInjectionDuringCharging_L3", rp->EVMaximumVarInjectionDuringCharging_L3, rp->EVMaximumVarInjectionDuringCharging_L3_isUsed);
    if (!r && rp->EVMinimumVarInjectionDuringCharging_isUsed) r = RAT(ns, "EVMinimumVarInjectionDuringCharging", rp->EVMinimumVarInjectionDuringCharging);
    r = r ? r : RAT(ns, "EVMaximumVarAbsorptionDuringDischarging", rp->EVMaximumVarAbsorptionDuringDischarging);
    r = r ? r : RAT_OPT(ns, "EVMaximumVarAbsorptionDuringDischarging_L2", rp->EVMaximumVarAbsorptionDuringDischarging_L2, rp->EVMaximumVarAbsorptionDuringDischarging_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVMaximumVarAbsorptionDuringDischarging_L3", rp->EVMaximumVarAbsorptionDuringDischarging_L3, rp->EVMaximumVarAbsorptionDuringDischarging_L3_isUsed);
    if (!r && rp->EVMinimumVarAbsorptionDuringDischarging_isUsed) r = RAT(ns, "EVMinimumVarAbsorptionDuringDischarging", rp->EVMinimumVarAbsorptionDuringDischarging);
    r = r ? r : RAT(ns, "EVMaximumVarInjectionDuringDischarging", rp->EVMaximumVarInjectionDuringDischarging);
    r = r ? r : RAT_OPT(ns, "EVMaximumVarInjectionDuringDischarging_L2", rp->EVMaximumVarInjectionDuringDischarging_L2, rp->EVMaximumVarInjectionDuringDischarging_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVMaximumVarInjectionDuringDischarging_L3", rp->EVMaximumVarInjectionDuringDischarging_L3, rp->EVMaximumVarInjectionDuringDischarging_L3_isUsed);
    if (!r && rp->EVMinimumVarInjectionDuringDischarging_isUsed) r = RAT(ns, "EVMinimumVarInjectionDuringDischarging", rp->EVMinimumVarInjectionDuringDischarging);
    r = r ? r : RAT(ns, "EVReactiveSusceptance", rp->EVReactiveSusceptance);
    r = r ? r : RAT_OPT(ns, "EVReactiveSusceptance_L2", rp->EVReactiveSusceptance_L2, rp->EVReactiveSusceptance_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVReactiveSusceptance_L3", rp->EVReactiveSusceptance_L3, rp->EVReactiveSusceptance_L3_isUsed);
    return r ? r : CLOSE(ns, "EVReactivePowerLimits");
}

static int append_ev_excitation_limits(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_EVExcitationLimitsType *e)
{
    int r = OPEN(ns, "EVExcitationLimits");
    r = r ? r : RAT(ns, "EVSpecifiedOverExcitedPowerFactor", e->EVSpecifiedOverExcitedPowerFactor);
    r = r ? r : RAT_OPT(ns, "EVSpecifiedOverExcitedPowerFactor_L2", e->EVSpecifiedOverExcitedPowerFactor_L2, e->EVSpecifiedOverExcitedPowerFactor_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVSpecifiedOverExcitedPowerFactor_L3", e->EVSpecifiedOverExcitedPowerFactor_L3, e->EVSpecifiedOverExcitedPowerFactor_L3_isUsed);
    r = r ? r : RAT(ns, "EVSpecifiedOverExcitedDischargePower", e->EVSpecifiedOverExcitedDischargePower);
    r = r ? r : RAT_OPT(ns, "EVSpecifiedOverExcitedDischargePower_L2", e->EVSpecifiedOverExcitedDischargePower_L2, e->EVSpecifiedOverExcitedDischargePower_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVSpecifiedOverExcitedDischargePower_L3", e->EVSpecifiedOverExcitedDischargePower_L3, e->EVSpecifiedOverExcitedDischargePower_L3_isUsed);
    r = r ? r : RAT(ns, "EVSpecifiedUnderExcitedPowerFactor", e->EVSpecifiedUnderExcitedPowerFactor);
    r = r ? r : RAT_OPT(ns, "EVSpecifiedUnderExcitedPowerFactor_L2", e->EVSpecifiedUnderExcitedPowerFactor_L2, e->EVSpecifiedUnderExcitedPowerFactor_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVSpecifiedUnderExcitedPowerFactor_L3", e->EVSpecifiedUnderExcitedPowerFactor_L3, e->EVSpecifiedUnderExcitedPowerFactor_L3_isUsed);
    r = r ? r : RAT(ns, "EVSpecifiedUnderExcitedDischargePower", e->EVSpecifiedUnderExcitedDischargePower);
    r = r ? r : RAT_OPT(ns, "EVSpecifiedUnderExcitedDischargePower_L2", e->EVSpecifiedUnderExcitedDischargePower_L2, e->EVSpecifiedUnderExcitedDischargePower_L2_isUsed);
    r = r ? r : RAT_OPT(ns, "EVSpecifiedUnderExcitedDischargePower_L3", e->EVSpecifiedUnderExcitedDischargePower_L3, e->EVSpecifiedUnderExcitedDischargePower_L3_isUsed);
    return r ? r : CLOSE(ns, "EVExcitationLimits");
}

// =========================================================================
// EV Inverter Details
// =========================================================================
static int append_ev_inverter(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_EVInverterDetailsType *inv)
{
    int r = OPEN(ns, "EVInverterDetails");
    STR_ELEM(ns, "EVInverterSwVersion", inv->EVInverterSwVersion.characters, inv->EVInverterSwVersion.charactersLen);
    if (!r && inv->EVInverterHwVersion_isUsed)
        { STR_ELEM(ns, "EVInverterHwVersion", inv->EVInverterHwVersion.characters, inv->EVInverterHwVersion.charactersLen); }
    STR_ELEM(ns, "EVInverterManufacturer", inv->EVInverterManufacturer.characters, inv->EVInverterManufacturer.charactersLen);
    STR_ELEM(ns, "EVInverterModel", inv->EVInverterModel.characters, inv->EVInverterModel.charactersLen);
    STR_ELEM(ns, "EVInverterSerialNumber", inv->EVInverterSerialNumber.characters, inv->EVInverterSerialNumber.charactersLen);
    return r ? r : CLOSE(ns, "EVInverterDetails");
}

// =========================================================================
// AC CPD Req Energy Transfer Modes
// =========================================================================
static int append_ac_cpd_req_etm(char *x, size_t xs,
    const struct iso20_ac_der_sae_AC_CPDReqEnergyTransferModeType *e)
{
    int r = OPEN(NS_AC, "AC_CPDReqEnergyTransferMode");
    r = r ? r : RAT(NS_AC, "EVMaximumChargePower", e->EVMaximumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumChargePower_L2", e->EVMaximumChargePower_L2, e->EVMaximumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumChargePower_L3", e->EVMaximumChargePower_L3, e->EVMaximumChargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVMinimumChargePower", e->EVMinimumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumChargePower_L2", e->EVMinimumChargePower_L2, e->EVMinimumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumChargePower_L3", e->EVMinimumChargePower_L3, e->EVMinimumChargePower_L3_isUsed);
    return r ? r : CLOSE(NS_AC, "AC_CPDReqEnergyTransferMode");
}

static int append_bpt_ac_cpd_req_etm(char *x, size_t xs,
    const struct iso20_ac_der_sae_BPT_AC_CPDReqEnergyTransferModeType *e)
{
    int r = OPEN(NS_AC, "BPT_AC_CPDReqEnergyTransferMode");
    r = r ? r : RAT(NS_AC, "EVMaximumChargePower", e->EVMaximumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumChargePower_L2", e->EVMaximumChargePower_L2, e->EVMaximumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumChargePower_L3", e->EVMaximumChargePower_L3, e->EVMaximumChargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVMinimumChargePower", e->EVMinimumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumChargePower_L2", e->EVMinimumChargePower_L2, e->EVMinimumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumChargePower_L3", e->EVMinimumChargePower_L3, e->EVMinimumChargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVMaximumDischargePower", e->EVMaximumDischargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumDischargePower_L2", e->EVMaximumDischargePower_L2, e->EVMaximumDischargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumDischargePower_L3", e->EVMaximumDischargePower_L3, e->EVMaximumDischargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVMinimumDischargePower", e->EVMinimumDischargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumDischargePower_L2", e->EVMinimumDischargePower_L2, e->EVMinimumDischargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumDischargePower_L3", e->EVMinimumDischargePower_L3, e->EVMinimumDischargePower_L3_isUsed);
    return r ? r : CLOSE(NS_AC, "BPT_AC_CPDReqEnergyTransferMode");
}

static int append_der_ac_cpd_req_etm(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_DER_AC_CPDReqEnergyTransferModeType *e)
{
    int r = OPEN(ns, "DER_AC_CPDReqEnergyTransferMode");
    r = r ? r : RAT(NS_AC, "EVMaximumChargePower", e->EVMaximumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumChargePower_L2", e->EVMaximumChargePower_L2, e->EVMaximumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumChargePower_L3", e->EVMaximumChargePower_L3, e->EVMaximumChargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVMinimumChargePower", e->EVMinimumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumChargePower_L2", e->EVMinimumChargePower_L2, e->EVMinimumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumChargePower_L3", e->EVMinimumChargePower_L3, e->EVMinimumChargePower_L3_isUsed);
    r = r ? r : ENUM_ELEM(ns, "EVProcessing", processing_str, e->EVProcessing);
    r = r ? r : RAT(NS_AC, "EVMaximumDischargePower", e->EVMaximumDischargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumDischargePower_L2", e->EVMaximumDischargePower_L2, e->EVMaximumDischargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumDischargePower_L3", e->EVMaximumDischargePower_L3, e->EVMaximumDischargePower_L3_isUsed);
    if (!r && e->EVMinimumDischargePower_isUsed) r = RAT(NS_AC, "EVMinimumDischargePower", e->EVMinimumDischargePower);
    if (!r && e->EVSessionTotalDischargeEnergyAvailable_isUsed) r = RAT(ns, "EVSessionTotalDischargeEnergyAvailable", e->EVSessionTotalDischargeEnergyAvailable);
    r = r ? r : append_ev_apparent_limits(x, xs, ns, &e->EVApparentPowerLimits);
    r = r ? r : append_ev_reactive_limits(x, xs, ns, &e->EVReactivePowerLimits);
    r = r ? r : append_ev_excitation_limits(x, xs, ns, &e->EVExcitationLimits);
    r = r ? r : append_ev_inverter(x, xs, ns, &e->EVInverterDetails);
    r = r ? r : ENUM_ELEM(ns, "IEEE1547NormalCategory", normalCat_str, e->IEEE1547NormalCategory);
    r = r ? r : ENUM_ELEM(ns, "IEEE1547AbnormalCategory", abnormalCat_str, e->IEEE1547AbnormalCategory);
    r = r ? r : RAT(ns, "EVNominalVoltage", e->EVNominalVoltage);
    r = r ? r : RAT(ns, "EVMaximumVoltage", e->EVMaximumVoltage);
    r = r ? r : RAT(ns, "EVMinimumVoltage", e->EVMinimumVoltage);
    r = r ? r : RAT(ns, "EVNominalVoltageOffset", e->EVNominalVoltageOffset);
    r = r ? r : BOOL_ELEM(ns, "J3072Certified", e->J3072Certified);
    r = r ? r : U64_ELEM(ns, "J3072CertificationDate", e->J3072CertificationDate);
    r = r ? r : UINT_ELEM(ns, "EVUseableWattHours", e->EVUseableWattHours);
    r = r ? r : U64_ELEM(ns, "EVUpdateTime", e->EVUpdateTime);
    r = r ? r : UINT_ELEM(ns, "SupportedModes", e->SupportedModes);
    r = r ? r : UINT_ELEM(ns, "EnabledModes", e->EnabledModes);
    return r ? r : CLOSE(ns, "DER_AC_CPDReqEnergyTransferMode");
}

// =========================================================================
// AC CPD Res Energy Transfer Modes
// =========================================================================
static int append_ac_cpd_res_etm(char *x, size_t xs,
    const struct iso20_ac_der_sae_AC_CPDResEnergyTransferModeType *e)
{
    int r = OPEN(NS_AC, "AC_CPDResEnergyTransferMode");
    r = r ? r : RAT(NS_AC, "EVSEMaximumChargePower", e->EVSEMaximumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVSEMaximumChargePower_L2", e->EVSEMaximumChargePower_L2, e->EVSEMaximumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVSEMaximumChargePower_L3", e->EVSEMaximumChargePower_L3, e->EVSEMaximumChargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVSEMinimumChargePower", e->EVSEMinimumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVSEMinimumChargePower_L2", e->EVSEMinimumChargePower_L2, e->EVSEMinimumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVSEMinimumChargePower_L3", e->EVSEMinimumChargePower_L3, e->EVSEMinimumChargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVSENominalFrequency", e->EVSENominalFrequency);
    if (!r && e->MaximumPowerAsymmetry_isUsed) r = RAT(NS_AC, "MaximumPowerAsymmetry", e->MaximumPowerAsymmetry);
    if (!r && e->EVSEPowerRampLimitation_isUsed) r = RAT(NS_AC, "EVSEPowerRampLimitation", e->EVSEPowerRampLimitation);
    if (!r && e->EVSEPresentActivePower_isUsed) r = RAT(NS_AC, "EVSEPresentActivePower", e->EVSEPresentActivePower);
    if (!r && e->EVSEPresentActivePower_L2_isUsed) r = RAT(NS_AC, "EVSEPresentActivePower_L2", e->EVSEPresentActivePower_L2);
    if (!r && e->EVSEPresentActivePower_L3_isUsed) r = RAT(NS_AC, "EVSEPresentActivePower_L3", e->EVSEPresentActivePower_L3);
    return r ? r : CLOSE(NS_AC, "AC_CPDResEnergyTransferMode");
}

static int append_der_ac_cpd_res_etm(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_DER_AC_CPDResEnergyTransferModeType *e)
{
    int r = OPEN(ns, "DER_AC_CPDResEnergyTransferMode");
    // Base AC CPD Res fields
    r = r ? r : RAT(NS_AC, "EVSEMaximumChargePower", e->EVSEMaximumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVSEMaximumChargePower_L2", e->EVSEMaximumChargePower_L2, e->EVSEMaximumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVSEMaximumChargePower_L3", e->EVSEMaximumChargePower_L3, e->EVSEMaximumChargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVSEMinimumChargePower", e->EVSEMinimumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVSEMinimumChargePower_L2", e->EVSEMinimumChargePower_L2, e->EVSEMinimumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVSEMinimumChargePower_L3", e->EVSEMinimumChargePower_L3, e->EVSEMinimumChargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVSENominalFrequency", e->EVSENominalFrequency);
    if (!r && e->MaximumPowerAsymmetry_isUsed) r = RAT(NS_AC, "MaximumPowerAsymmetry", e->MaximumPowerAsymmetry);
    if (!r && e->EVSEPowerRampLimitation_isUsed) r = RAT(NS_AC, "EVSEPowerRampLimitation", e->EVSEPowerRampLimitation);
    if (!r && e->EVSEPresentActivePower_isUsed) r = RAT(NS_AC, "EVSEPresentActivePower", e->EVSEPresentActivePower);
    // DER-specific fields
    r = r ? r : ENUM_ELEM(NS_CT, "EVSEProcessing", processing_str, e->EVSEProcessing);
    if (!r && e->EVSEStatus_isUsed) r = append_evse_status(x, xs, &e->EVSEStatus);
    r = r ? r : append_der_control_cpd_res(x, xs, ns, &e->DERControlCPDRes);
    if (!r && e->EVSENominalChargePower_isUsed) r = RAT(ns, "EVSENominalChargePower", e->EVSENominalChargePower);
    if (!r && e->EVSENominalDischargePower_isUsed) r = RAT(ns, "EVSENominalDischargePower", e->EVSENominalDischargePower);
    r = r ? r : RAT(NS_AC, "EVSEMaximumDischargePower", e->EVSEMaximumDischargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVSEMaximumDischargePower_L2", e->EVSEMaximumDischargePower_L2, e->EVSEMaximumDischargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVSEMaximumDischargePower_L3", e->EVSEMaximumDischargePower_L3, e->EVSEMaximumDischargePower_L3_isUsed);
    r = r ? r : append_evse_reactive_limits(x, xs, ns, &e->EVSEReactivePowerLimits);
    r = r ? r : append_grid_limits(x, xs, ns, &e->GridLimits);
    r = r ? r : ENUM_ELEM(ns, "RequiredDEROperatingMode", opMode_str, e->RequiredDEROperatingMode);
    r = r ? r : ENUM_ELEM(ns, "GridConnectionMode", gridConn_str, e->GridConnectionMode);
    r = r ? r : U64_ELEM(ns, "EVSEUpdateTime", e->EVSEUpdateTime);
    return r ? r : CLOSE(ns, "DER_AC_CPDResEnergyTransferMode");
}

// =========================================================================
// DER Scheduled/Dynamic CL Res Control Modes
// =========================================================================
static int append_der_sched_cl_res(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_DER_Scheduled_AC_CLResControlModeType *m)
{
    int r = OPEN(ns, "DER_Scheduled_AC_CLResControlMode");
    if (!r && m->EVSETargetActivePower_isUsed) r = RAT(NS_AC, "EVSETargetActivePower", m->EVSETargetActivePower);
    if (!r && m->EVSETargetActivePower_L2_isUsed) r = RAT(NS_AC, "EVSETargetActivePower_L2", m->EVSETargetActivePower_L2);
    if (!r && m->EVSETargetActivePower_L3_isUsed) r = RAT(NS_AC, "EVSETargetActivePower_L3", m->EVSETargetActivePower_L3);
    if (!r && m->EVSETargetReactivePower_isUsed) r = RAT(NS_AC, "EVSETargetReactivePower", m->EVSETargetReactivePower);
    if (!r && m->EVSEPresentActivePower_isUsed) r = RAT(NS_AC, "EVSEPresentActivePower", m->EVSEPresentActivePower);
    r = r ? r : append_der_control_cl_res(x, xs, ns, &m->DERControlCLRes);
    if (!r && m->EVSEMaximumChargePower_isUsed) r = RAT(NS_AC, "EVSEMaximumChargePower", m->EVSEMaximumChargePower);
    if (!r && m->EVSEMaximumDischargePower_isUsed) r = RAT(NS_AC, "EVSEMaximumDischargePower", m->EVSEMaximumDischargePower);
    if (!r && m->RequiredDEROperatingMode_isUsed) r = ENUM_ELEM(ns, "RequiredDEROperatingMode", opMode_str, m->RequiredDEROperatingMode);
    if (!r && m->GridConnectionMode_isUsed) r = ENUM_ELEM(ns, "GridConnectionMode", gridConn_str, m->GridConnectionMode);
    return r ? r : CLOSE(ns, "DER_Scheduled_AC_CLResControlMode");
}

static int append_der_dyn_cl_res(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_DER_Dynamic_AC_CLResControlModeType *m)
{
    int r = OPEN(ns, "DER_Dynamic_AC_CLResControlMode");
    if (!r && m->DepartureTime_isUsed) r = UINT_ELEM(NS_CT, "DepartureTime", m->DepartureTime);
    if (!r && m->MinimumSOC_isUsed) r = INT_ELEM(NS_CT, "MinimumSOC", m->MinimumSOC);
    if (!r && m->TargetSOC_isUsed) r = INT_ELEM(NS_CT, "TargetSOC", m->TargetSOC);
    if (!r && m->AckMaxDelay_isUsed) r = UINT_ELEM(NS_CT, "AckMaxDelay", m->AckMaxDelay);
    r = r ? r : RAT(NS_AC, "EVSETargetActivePower", m->EVSETargetActivePower);
    if (!r && m->EVSETargetActivePower_L2_isUsed) r = RAT(NS_AC, "EVSETargetActivePower_L2", m->EVSETargetActivePower_L2);
    if (!r && m->EVSETargetActivePower_L3_isUsed) r = RAT(NS_AC, "EVSETargetActivePower_L3", m->EVSETargetActivePower_L3);
    if (!r && m->EVSETargetReactivePower_isUsed) r = RAT(NS_AC, "EVSETargetReactivePower", m->EVSETargetReactivePower);
    if (!r && m->EVSEPresentActivePower_isUsed) r = RAT(NS_AC, "EVSEPresentActivePower", m->EVSEPresentActivePower);
    r = r ? r : append_der_control_cl_res(x, xs, ns, &m->DERControlCLRes);
    if (!r && m->EVSEMaximumChargePower_isUsed) r = RAT(NS_AC, "EVSEMaximumChargePower", m->EVSEMaximumChargePower);
    if (!r && m->EVSEMaximumDischargePower_isUsed) r = RAT(NS_AC, "EVSEMaximumDischargePower", m->EVSEMaximumDischargePower);
    if (!r && m->RequiredDEROperatingMode_isUsed) r = ENUM_ELEM(ns, "RequiredDEROperatingMode", opMode_str, m->RequiredDEROperatingMode);
    if (!r && m->GridConnectionMode_isUsed) r = ENUM_ELEM(ns, "GridConnectionMode", gridConn_str, m->GridConnectionMode);
    return r ? r : CLOSE(ns, "DER_Dynamic_AC_CLResControlMode");
}

// =========================================================================
// DER Scheduled/Dynamic CL Req Control Modes
// =========================================================================
static int append_der_sched_cl_req(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_DER_Scheduled_AC_CLReqControlModeType *m)
{
    int r = OPEN(ns, "DER_Scheduled_AC_CLReqControlMode");
    if (!r && m->EVTargetEnergyRequest_isUsed) r = RAT(NS_CT, "EVTargetEnergyRequest", m->EVTargetEnergyRequest);
    if (!r && m->EVMaximumEnergyRequest_isUsed) r = RAT(NS_CT, "EVMaximumEnergyRequest", m->EVMaximumEnergyRequest);
    if (!r && m->EVMinimumEnergyRequest_isUsed) r = RAT(NS_CT, "EVMinimumEnergyRequest", m->EVMinimumEnergyRequest);
    if (!r && m->EVMaximumChargePower_isUsed) r = RAT(NS_AC, "EVMaximumChargePower", m->EVMaximumChargePower);
    if (!r && m->EVMaximumChargePower_L2_isUsed) r = RAT(NS_AC, "EVMaximumChargePower_L2", m->EVMaximumChargePower_L2);
    if (!r && m->EVMaximumChargePower_L3_isUsed) r = RAT(NS_AC, "EVMaximumChargePower_L3", m->EVMaximumChargePower_L3);
    if (!r && m->EVMinimumChargePower_isUsed) r = RAT(NS_AC, "EVMinimumChargePower", m->EVMinimumChargePower);
    r = r ? r : RAT(NS_AC, "EVPresentActivePower", m->EVPresentActivePower);
    if (!r && m->EVPresentActivePower_L2_isUsed) r = RAT(NS_AC, "EVPresentActivePower_L2", m->EVPresentActivePower_L2);
    if (!r && m->EVPresentActivePower_L3_isUsed) r = RAT(NS_AC, "EVPresentActivePower_L3", m->EVPresentActivePower_L3);
    if (!r && m->EVPresentReactivePower_isUsed) r = RAT(NS_AC, "EVPresentReactivePower", m->EVPresentReactivePower);
    r = r ? r : RAT(ns, "EVPresentVoltage", m->EVPresentVoltage);
    r = r ? r : RAT(ns, "EVPresentFrequency", m->EVPresentFrequency);
    if (!r && m->EVMaximumDischargePower_isUsed) r = RAT(NS_AC, "EVMaximumDischargePower", m->EVMaximumDischargePower);
    if (!r && m->EVMaximumDischargePower_L2_isUsed) r = RAT(NS_AC, "EVMaximumDischargePower_L2", m->EVMaximumDischargePower_L2);
    if (!r && m->EVMaximumDischargePower_L3_isUsed) r = RAT(NS_AC, "EVMaximumDischargePower_L3", m->EVMaximumDischargePower_L3);
    if (!r && m->EVMinimumDischargePower_isUsed) r = RAT(NS_AC, "EVMinimumDischargePower", m->EVMinimumDischargePower);
    r = r ? r : ENUM_ELEM(ns, "DEROperationalState", opState_str, m->DEROperationalState);
    r = r ? r : ENUM_ELEM(ns, "DERConnectionStatus", connStatus_str, m->DERConnectionStatus);
    r = r ? r : U64_ELEM(ns, "EVUpdateTime", m->EVUpdateTime);
    if (!r && m->EVMinimumChargingDuration_isUsed) r = UINT_ELEM(ns, "EVMinimumChargingDuration", m->EVMinimumChargingDuration);
    if (!r && m->EVDurationMaximumChargeRate_isUsed) r = UINT_ELEM(ns, "EVDurationMaximumChargeRate", m->EVDurationMaximumChargeRate);
    if (!r && m->EVDurationMaximumDischargeRate_isUsed) r = UINT_ELEM(ns, "EVDurationMaximumDischargeRate", m->EVDurationMaximumDischargeRate);
    r = r ? r : UINT_ELEM(ns, "DERAlarmStatus", m->DERAlarmStatus);
    r = r ? r : UINT_ELEM(ns, "EnabledModes", m->EnabledModes);
    return r ? r : CLOSE(ns, "DER_Scheduled_AC_CLReqControlMode");
}

static int append_der_dyn_cl_req(char *x, size_t xs, const char *ns,
    const struct iso20_ac_der_sae_DER_Dynamic_AC_CLReqControlModeType *m)
{
    int r = OPEN(ns, "DER_Dynamic_AC_CLReqControlMode");
    if (!r && m->DepartureTime_isUsed) r = UINT_ELEM(NS_CT, "DepartureTime", m->DepartureTime);
    r = r ? r : RAT(NS_CT, "EVTargetEnergyRequest", m->EVTargetEnergyRequest);
    r = r ? r : RAT(NS_CT, "EVMaximumEnergyRequest", m->EVMaximumEnergyRequest);
    r = r ? r : RAT(NS_CT, "EVMinimumEnergyRequest", m->EVMinimumEnergyRequest);
    r = r ? r : RAT(NS_AC, "EVMaximumChargePower", m->EVMaximumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumChargePower_L2", m->EVMaximumChargePower_L2, m->EVMaximumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumChargePower_L3", m->EVMaximumChargePower_L3, m->EVMaximumChargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVMinimumChargePower", m->EVMinimumChargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumChargePower_L2", m->EVMinimumChargePower_L2, m->EVMinimumChargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumChargePower_L3", m->EVMinimumChargePower_L3, m->EVMinimumChargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVPresentActivePower", m->EVPresentActivePower);
    if (!r && m->EVPresentActivePower_L2_isUsed) r = RAT(NS_AC, "EVPresentActivePower_L2", m->EVPresentActivePower_L2);
    if (!r && m->EVPresentActivePower_L3_isUsed) r = RAT(NS_AC, "EVPresentActivePower_L3", m->EVPresentActivePower_L3);
    r = r ? r : RAT(NS_AC, "EVPresentReactivePower", m->EVPresentReactivePower);
    if (!r && m->EVPresentReactivePower_L2_isUsed) r = RAT(NS_AC, "EVPresentReactivePower_L2", m->EVPresentReactivePower_L2);
    if (!r && m->EVPresentReactivePower_L3_isUsed) r = RAT(NS_AC, "EVPresentReactivePower_L3", m->EVPresentReactivePower_L3);
    r = r ? r : RAT(NS_AC, "EVMaximumDischargePower", m->EVMaximumDischargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumDischargePower_L2", m->EVMaximumDischargePower_L2, m->EVMaximumDischargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMaximumDischargePower_L3", m->EVMaximumDischargePower_L3, m->EVMaximumDischargePower_L3_isUsed);
    r = r ? r : RAT(NS_AC, "EVMinimumDischargePower", m->EVMinimumDischargePower);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumDischargePower_L2", m->EVMinimumDischargePower_L2, m->EVMinimumDischargePower_L2_isUsed);
    r = r ? r : RAT_OPT(NS_AC, "EVMinimumDischargePower_L3", m->EVMinimumDischargePower_L3, m->EVMinimumDischargePower_L3_isUsed);
    r = r ? r : RAT(ns, "EVPresentVoltage", m->EVPresentVoltage);
    r = r ? r : RAT(ns, "EVPresentFrequency", m->EVPresentFrequency);
    if (!r && m->EVSessionTotalDischargeEnergyAvailable_isUsed) r = RAT(ns, "EVSessionTotalDischargeEnergyAvailable", m->EVSessionTotalDischargeEnergyAvailable);
    if (!r && m->EVMaximumV2XEnergyRequest_isUsed) r = RAT(NS_AC, "EVMaximumV2XEnergyRequest", m->EVMaximumV2XEnergyRequest);
    if (!r && m->EVMinimumV2XEnergyRequest_isUsed) r = RAT(NS_AC, "EVMinimumV2XEnergyRequest", m->EVMinimumV2XEnergyRequest);
    r = r ? r : ENUM_ELEM(ns, "DEROperationalState", opState_str, m->DEROperationalState);
    r = r ? r : ENUM_ELEM(ns, "DERConnectionStatus", connStatus_str, m->DERConnectionStatus);
    r = r ? r : U64_ELEM(ns, "EVUpdateTime", m->EVUpdateTime);
    r = r ? r : UINT_ELEM(ns, "EVMinimumChargingDuration", m->EVMinimumChargingDuration);
    r = r ? r : UINT_ELEM(ns, "EVDurationMaximumChargeRate", m->EVDurationMaximumChargeRate);
    r = r ? r : UINT_ELEM(ns, "EVDurationMaximumDischargeRate", m->EVDurationMaximumDischargeRate);
    r = r ? r : UINT_ELEM(ns, "DERAlarmStatus", m->DERAlarmStatus);
    r = r ? r : UINT_ELEM(ns, "EnabledModes", m->EnabledModes);
    return r ? r : CLOSE(ns, "DER_Dynamic_AC_CLReqControlMode");
}

// =========================================================================
// Top-level SAE message bodies
// =========================================================================

// SAE CPD Req
static int append_sae_cpd_req_body(char *x, size_t xs,
    const struct iso20_ac_der_sae_AC_ChargeParameterDiscoveryReqType *m)
{
    int r = 0;
    if (!r && m->AC_CPDReqEnergyTransferMode_isUsed)
        r = append_ac_cpd_req_etm(x, xs, &m->AC_CPDReqEnergyTransferMode);
    if (!r && m->BPT_AC_CPDReqEnergyTransferMode_isUsed)
        r = append_bpt_ac_cpd_req_etm(x, xs, &m->BPT_AC_CPDReqEnergyTransferMode);
    if (!r && m->DER_AC_CPDReqEnergyTransferMode_isUsed)
        r = append_der_ac_cpd_req_etm(x, xs, NS_SAE, &m->DER_AC_CPDReqEnergyTransferMode);
    return r;
}

// SAE CPD Res
static int append_sae_cpd_res_body(char *x, size_t xs,
    const struct iso20_ac_der_sae_AC_ChargeParameterDiscoveryResType *m)
{
    int r = ENUM_ELEM(NS_CT, "ResponseCode", responseCode_str, m->ResponseCode);
    if (!r && m->AC_CPDResEnergyTransferMode_isUsed)
        r = append_ac_cpd_res_etm(x, xs, &m->AC_CPDResEnergyTransferMode);
    if (!r && m->DER_AC_CPDResEnergyTransferMode_isUsed)
        r = append_der_ac_cpd_res_etm(x, xs, NS_SAE, &m->DER_AC_CPDResEnergyTransferMode);
    return r;
}

// SAE ChargeLoop Req
static int append_sae_cl_req_body(char *x, size_t xs,
    const struct iso20_ac_der_sae_AC_ChargeLoopReqType *m)
{
    int r = 0;
    if (!r && m->DisplayParameters_isUsed) {
        r = OPEN(NS_CT, "DisplayParameters");
        if (!r && m->DisplayParameters.PresentSOC_isUsed) r = INT_ELEM(NS_CT, "PresentSOC", m->DisplayParameters.PresentSOC);
        if (!r && m->DisplayParameters.MinimumSOC_isUsed) r = INT_ELEM(NS_CT, "MinimumSOC", m->DisplayParameters.MinimumSOC);
        if (!r && m->DisplayParameters.TargetSOC_isUsed) r = INT_ELEM(NS_CT, "TargetSOC", m->DisplayParameters.TargetSOC);
        if (!r && m->DisplayParameters.MaximumSOC_isUsed) r = INT_ELEM(NS_CT, "MaximumSOC", m->DisplayParameters.MaximumSOC);
        if (!r && m->DisplayParameters.ChargingComplete_isUsed) r = BOOL_ELEM(NS_CT, "ChargingComplete", m->DisplayParameters.ChargingComplete);
        if (!r && m->DisplayParameters.BatteryEnergyCapacity_isUsed) r = RAT(NS_CT, "BatteryEnergyCapacity", m->DisplayParameters.BatteryEnergyCapacity);
        if (!r && m->DisplayParameters.InletHot_isUsed) r = BOOL_ELEM(NS_CT, "InletHot", m->DisplayParameters.InletHot);
        r = r ? r : CLOSE(NS_CT, "DisplayParameters");
    }
    r = r ? r : BOOL_ELEM(NS_CT, "MeterInfoRequested", m->MeterInfoRequested);
    // Control modes (only one will be set)
    if (!r && m->DER_Scheduled_AC_CLReqControlMode_isUsed)
        r = append_der_sched_cl_req(x, xs, NS_SAE, &m->DER_Scheduled_AC_CLReqControlMode);
    if (!r && m->DER_Dynamic_AC_CLReqControlMode_isUsed)
        r = append_der_dyn_cl_req(x, xs, NS_SAE, &m->DER_Dynamic_AC_CLReqControlMode);
    // Base AC control modes (less likely but possible)
    if (!r && m->Scheduled_AC_CLReqControlMode_isUsed) r = SELF_CLOSE(NS_AC, "Scheduled_AC_CLReqControlMode");
    if (!r && m->Dynamic_AC_CLReqControlMode_isUsed) r = SELF_CLOSE(NS_AC, "Dynamic_AC_CLReqControlMode");
    if (!r && m->BPT_Scheduled_AC_CLReqControlMode_isUsed) r = SELF_CLOSE(NS_AC, "BPT_Scheduled_AC_CLReqControlMode");
    if (!r && m->BPT_Dynamic_AC_CLReqControlMode_isUsed) r = SELF_CLOSE(NS_AC, "BPT_Dynamic_AC_CLReqControlMode");
    return r;
}

// SAE ChargeLoop Res
static int append_sae_cl_res_body(char *x, size_t xs,
    const struct iso20_ac_der_sae_AC_ChargeLoopResType *m)
{
    int r = ENUM_ELEM(NS_CT, "ResponseCode", responseCode_str, m->ResponseCode);
    if (!r && m->EVSEStatus_isUsed) r = append_evse_status(x, xs, &m->EVSEStatus);
    if (!r && m->MeterInfo_isUsed) r = append_meter_info(x, xs, &m->MeterInfo);
    if (!r && m->EVSETargetFrequency_isUsed) r = RAT(NS_AC, "EVSETargetFrequency", m->EVSETargetFrequency);
    // DER control modes (only one will be set)
    if (!r && m->DER_Scheduled_AC_CLResControlMode_isUsed)
        r = append_der_sched_cl_res(x, xs, NS_SAE, &m->DER_Scheduled_AC_CLResControlMode);
    if (!r && m->DER_Dynamic_AC_CLResControlMode_isUsed)
        r = append_der_dyn_cl_res(x, xs, NS_SAE, &m->DER_Dynamic_AC_CLResControlMode);
    // Base AC control modes
    if (!r && m->Scheduled_AC_CLResControlMode_isUsed) r = SELF_CLOSE(NS_AC, "Scheduled_AC_CLResControlMode");
    if (!r && m->Dynamic_AC_CLResControlMode_isUsed) r = SELF_CLOSE(NS_AC, "Dynamic_AC_CLResControlMode");
    if (!r && m->BPT_Scheduled_AC_CLResControlMode_isUsed) r = SELF_CLOSE(NS_AC, "BPT_Scheduled_AC_CLResControlMode");
    if (!r && m->BPT_Dynamic_AC_CLResControlMode_isUsed) r = SELF_CLOSE(NS_AC, "BPT_Dynamic_AC_CLResControlMode");
    return r;
}

// ===========================================================================
// Top-level: SAE exiDocument -> XML
// ===========================================================================
int der_sae_exiDoc_to_xml(const struct iso20_ac_der_sae_exiDocument *doc,
                           char *xmlOut, size_t xmlOut_size)
{
    char *x = xmlOut; size_t xs = xmlOut_size;

    if (doc->AC_ChargeParameterDiscoveryReq_isUsed) {
        int r = xcat(x, xs, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>");
        r = r ? r : OPEN(NS_SAE, "AC_ChargeParameterDiscoveryReq");
        r = r ? r : append_header_sae(x, xs, &doc->AC_ChargeParameterDiscoveryReq.Header);
        r = r ? r : append_sae_cpd_req_body(x, xs, &doc->AC_ChargeParameterDiscoveryReq);
        return r ? r : CLOSE(NS_SAE, "AC_ChargeParameterDiscoveryReq");
    }
    if (doc->AC_ChargeParameterDiscoveryRes_isUsed) {
        int r = xcat(x, xs, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>");
        r = r ? r : OPEN(NS_SAE, "AC_ChargeParameterDiscoveryRes");
        r = r ? r : append_header_sae(x, xs, &doc->AC_ChargeParameterDiscoveryRes.Header);
        r = r ? r : append_sae_cpd_res_body(x, xs, &doc->AC_ChargeParameterDiscoveryRes);
        return r ? r : CLOSE(NS_SAE, "AC_ChargeParameterDiscoveryRes");
    }
    if (doc->AC_ChargeLoopReq_isUsed) {
        int r = xcat(x, xs, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>");
        r = r ? r : OPEN(NS_SAE, "AC_ChargeLoopReq");
        r = r ? r : append_header_sae(x, xs, &doc->AC_ChargeLoopReq.Header);
        r = r ? r : append_sae_cl_req_body(x, xs, &doc->AC_ChargeLoopReq);
        return r ? r : CLOSE(NS_SAE, "AC_ChargeLoopReq");
    }
    if (doc->AC_ChargeLoopRes_isUsed) {
        int r = xcat(x, xs, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>");
        r = r ? r : OPEN(NS_SAE, "AC_ChargeLoopRes");
        r = r ? r : append_header_sae(x, xs, &doc->AC_ChargeLoopRes.Header);
        r = r ? r : append_sae_cl_res_body(x, xs, &doc->AC_ChargeLoopRes);
        return r ? r : CLOSE(NS_SAE, "AC_ChargeLoopRes");
    }

    // Sub-schema elements (empty self-closed)
    #define SAE_SUB(field, tag) \
        if (doc->field##_isUsed) { \
            int r = xcat(x, xs, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"); \
            return r ? r : SELF_CLOSE(NS_SAE, tag); \
        }
    SAE_SUB(AC_CPDReqEnergyTransferMode, "AC_CPDReqEnergyTransferMode")
    SAE_SUB(AC_CPDResEnergyTransferMode, "AC_CPDResEnergyTransferMode")
    SAE_SUB(DER_AC_CPDReqEnergyTransferMode, "DER_AC_CPDReqEnergyTransferMode")
    SAE_SUB(DER_AC_CPDResEnergyTransferMode, "DER_AC_CPDResEnergyTransferMode")
    SAE_SUB(CLReqControlMode, "CLReqControlMode")
    SAE_SUB(CLResControlMode, "CLResControlMode")
    SAE_SUB(Dynamic_AC_CLReqControlMode, "Dynamic_AC_CLReqControlMode")
    SAE_SUB(Dynamic_AC_CLResControlMode, "Dynamic_AC_CLResControlMode")
    SAE_SUB(DER_Dynamic_AC_CLReqControlMode, "DER_Dynamic_AC_CLReqControlMode")
    SAE_SUB(DER_Dynamic_AC_CLResControlMode, "DER_Dynamic_AC_CLResControlMode")
    SAE_SUB(Scheduled_AC_CLReqControlMode, "Scheduled_AC_CLReqControlMode")
    SAE_SUB(Scheduled_AC_CLResControlMode, "Scheduled_AC_CLResControlMode")
    SAE_SUB(DER_Scheduled_AC_CLReqControlMode, "DER_Scheduled_AC_CLReqControlMode")
    SAE_SUB(DER_Scheduled_AC_CLResControlMode, "DER_Scheduled_AC_CLResControlMode")
    SAE_SUB(FrequencyDroop, "FrequencyDroop")
    SAE_SUB(BPT_AC_CPDReqEnergyTransferMode, "BPT_AC_CPDReqEnergyTransferMode")
    SAE_SUB(BPT_AC_CPDResEnergyTransferMode, "BPT_AC_CPDResEnergyTransferMode")
    SAE_SUB(BPT_Scheduled_AC_CLReqControlMode, "BPT_Scheduled_AC_CLReqControlMode")
    SAE_SUB(BPT_Scheduled_AC_CLResControlMode, "BPT_Scheduled_AC_CLResControlMode")
    SAE_SUB(BPT_Dynamic_AC_CLReqControlMode, "BPT_Dynamic_AC_CLReqControlMode")
    SAE_SUB(BPT_Dynamic_AC_CLResControlMode, "BPT_Dynamic_AC_CLResControlMode")
    #undef SAE_SUB

    return xcat(x, xs, "<?xml version=\"1.0\" encoding=\"UTF-8\"?><Unknown_AC_DER_SAE/>");
}

// ===========================================================================
// Top-level: IEC exiDocument -> XML (mirrors SAE structure)
// ===========================================================================
int der_iec_exiDoc_to_xml(const struct iso20_ac_der_iec_exiDocument *doc,
                           char *xmlOut, size_t xmlOut_size)
{
    char *x = xmlOut; size_t xs = xmlOut_size;

    // IEC messages — Header + minimal body (IEC has same structure as SAE)
    #define IEC_MSG(field, tag) \
        if (doc->field##_isUsed) { \
            int r = xcat(x, xs, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"); \
            r = r ? r : OPEN(NS_IEC, tag); \
            r = r ? r : append_header_iec(x, xs, &doc->field.Header); \
            return r ? r : CLOSE(NS_IEC, tag); \
        }
    IEC_MSG(AC_ChargeParameterDiscoveryReq, "AC_ChargeParameterDiscoveryReq")
    IEC_MSG(AC_ChargeParameterDiscoveryRes, "AC_ChargeParameterDiscoveryRes")
    IEC_MSG(AC_ChargeLoopReq, "AC_ChargeLoopReq")
    IEC_MSG(AC_ChargeLoopRes, "AC_ChargeLoopRes")
    #undef IEC_MSG

    // Sub-schema elements
    #define IEC_SUB(field, tag) \
        if (doc->field##_isUsed) { \
            int r = xcat(x, xs, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"); \
            return r ? r : SELF_CLOSE(NS_IEC, tag); \
        }
    IEC_SUB(AC_CPDReqEnergyTransferMode, "AC_CPDReqEnergyTransferMode")
    IEC_SUB(AC_CPDResEnergyTransferMode, "AC_CPDResEnergyTransferMode")
    IEC_SUB(DER_AC_CPDReqEnergyTransferMode, "DER_AC_CPDReqEnergyTransferMode")
    IEC_SUB(DER_AC_CPDResEnergyTransferMode, "DER_AC_CPDResEnergyTransferMode")
    IEC_SUB(CLReqControlMode, "CLReqControlMode")
    IEC_SUB(CLResControlMode, "CLResControlMode")
    IEC_SUB(Dynamic_AC_CLReqControlMode, "Dynamic_AC_CLReqControlMode")
    IEC_SUB(Dynamic_AC_CLResControlMode, "Dynamic_AC_CLResControlMode")
    IEC_SUB(DER_Dynamic_AC_CLReqControlMode, "DER_Dynamic_AC_CLReqControlMode")
    IEC_SUB(DER_Dynamic_AC_CLResControlMode, "DER_Dynamic_AC_CLResControlMode")
    IEC_SUB(Scheduled_AC_CLReqControlMode, "Scheduled_AC_CLReqControlMode")
    IEC_SUB(Scheduled_AC_CLResControlMode, "Scheduled_AC_CLResControlMode")
    IEC_SUB(DER_Scheduled_AC_CLReqControlMode, "DER_Scheduled_AC_CLReqControlMode")
    IEC_SUB(DER_Scheduled_AC_CLResControlMode, "DER_Scheduled_AC_CLResControlMode")
    IEC_SUB(BPT_AC_CPDReqEnergyTransferMode, "BPT_AC_CPDReqEnergyTransferMode")
    IEC_SUB(BPT_AC_CPDResEnergyTransferMode, "BPT_AC_CPDResEnergyTransferMode")
    IEC_SUB(BPT_Scheduled_AC_CLReqControlMode, "BPT_Scheduled_AC_CLReqControlMode")
    IEC_SUB(BPT_Scheduled_AC_CLResControlMode, "BPT_Scheduled_AC_CLResControlMode")
    IEC_SUB(BPT_Dynamic_AC_CLReqControlMode, "BPT_Dynamic_AC_CLReqControlMode")
    IEC_SUB(BPT_Dynamic_AC_CLResControlMode, "BPT_Dynamic_AC_CLResControlMode")
    #undef IEC_SUB

    return xcat(x, xs, "<?xml version=\"1.0\" encoding=\"UTF-8\"?><Unknown_AC_DER_IEC/>");
}
