// The RC4 messages of GSS-API: genuine ones have to be accepted, changed ones refused. This runs the real arcfour.c and
// ct_memcmp() on the build host. The checksum and the cipher are simple stand-ins, as only the checks around them matter.
//
//   mkdir empty && touch empty/config.h empty/roken.h && cc -Iempty darling/tests/arcfour-integrity.c -o t && ./t
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GSSKRB5_LOCL_H // instead of the real header, which needs most of Heimdal
typedef uint32_t OM_uint32;
typedef unsigned char u_char;
typedef int krb5_error_code, gss_qop_t, krb5_enctype;
typedef void *krb5_context;
typedef struct { size_t length; void *data; } octets;
typedef struct { krb5_enctype keytype; octets keyvalue; } krb5_keyblock;
typedef struct { int cksumtype; octets checksum; } Checksum;
typedef krb5_keyblock *krb5_crypto;
typedef struct { size_t length; void *value; } gss_buffer_desc, *gss_buffer_t;
typedef struct { int more_flags, ctx_id_mutex; int32_t *auth_context; struct { void *order; } gk5c; } *gsskrb5_ctx;
typedef struct { uint32_t state; } EVP_CIPHER_CTX;

enum { GSS_S_COMPLETE, GSS_S_BAD_MECH, GSS_S_BAD_SIG, GSS_S_FAILURE, GSS_S_BAD_MIC = GSS_S_BAD_SIG };
enum { KRB5_KU_USAGE_SEAL = 22, KRB5_KU_USAGE_SIGN };
enum { KRB5_ENCTYPE_ARCFOUR_HMAC_MD5 = 23, KRB5_ENCTYPE_ARCFOUR_HMAC_MD5_56, CKSUMTYPE_RSA_MD5 = 7, LOCAL = 1 };
#define GSS_KRB5_MECHANISM NULL
#define IS_DCE_STYLE(context) 0
#define HEIMDAL_MUTEX_lock(m) ((void)(m))
#define HEIMDAL_MUTEX_unlock(m) ((void)(m))

static uint32_t mix(uint32_t h, const void *data, size_t size)
{
	for (const u_char *p = data; size--; ++p) h = (h ^ *p) * 16777619u;
	return h;
}
static void fill(octets *out, uint32_t h)
{
	for (size_t i = 0; i < out->length; ++i) ((u_char *)out->data)[i] = (h = h * 1103515245u + 12345) >> 16;
}
static int krb5_hmac(krb5_context c, int type, const void *data, size_t size, unsigned usage, krb5_keyblock *key, Checksum *out)
{
	fill(&out->checksum, mix(mix(2166136261u, key->keyvalue.data, key->keyvalue.length), data, size));
	return 0;
}
static int krb5_crypto_init(krb5_context c, krb5_keyblock *key, int type, krb5_crypto *crypto) { *crypto = key; return 0; }
static void krb5_crypto_destroy(krb5_context c, krb5_crypto crypto) {}
static int krb5_create_checksum(krb5_context c, krb5_crypto key, unsigned usage, int type, void *data, size_t size, Checksum *out)
{
	out->checksum.length = 16;
	out->checksum.data = malloc(16);
	return krb5_hmac(c, type, data, size, usage, key, out);
}
static void free_Checksum(Checksum *c) { free(c->checksum.data); }
static void krb5_generate_random_block(void *p, size_t size) { memset(p, 0x5c, size); }
static void krb5_auth_con_getlocalseqnumber(krb5_context c, int32_t *auth, int32_t *n) { *n = *auth; }
static void krb5_auth_con_setlocalseqnumber(krb5_context c, int32_t *auth, int32_t n) { *auth = n; }

#define EVP_CIPHER_CTX_init(c) ((void)(c))
#define EVP_CIPHER_CTX_cleanup(c) ((void)(c))
#define EVP_rc4() NULL
#define EVP_CipherInit_ex(c, cipher, engine, key, iv, enc) ((c)->state = mix(1, key, 16))
static void EVP_Cipher(EVP_CIPHER_CTX *c, void *out, const void *in, size_t size)
{
	for (size_t i = 0; i < size; ++i) ((u_char *)out)[i] = ((const u_char *)in)[i] ^ (c->state = c->state * 1103515245u + 12345) >> 16;
}

// the header in front of a token is its length here
static void _gssapi_encap_length(size_t size, size_t *len, size_t *total, void *mech) { *len = size; *total = size + 4; }
#define _gsskrb5_encap_length(size, len, total, mech) _gssapi_encap_length((size) + 2, len, total, mech) // and the type
static u_char *_gssapi_make_mech_header(void *p, size_t len, void *mech) { memset(p, 0, 4); return (u_char *)p + 4; }
static OM_uint32 _gssapi_verify_mech_header(u_char **p, size_t len, void *mech) { *p += 4; return 0; }
static OM_uint32 _gsskrb5_verify_header(u_char **p, size_t len, const char *type, void *mech)
{
	*p += 6;
	return memcmp(*p - 2, type, 2) ? GSS_S_BAD_MECH : 0;
}
static void _gsskrb5_release_buffer(OM_uint32 *minor, gss_buffer_t b) { free(b->value); b->value = NULL; b->length = 0; }
static void _gss_mg_encode_be_uint32(uint32_t n, u_char *p) { p[0] = n >> 24; p[1] = n >> 16; p[2] = n >> 8; p[3] = n; }
static void _gss_mg_decode_be_uint32(const void *v, uint32_t *n) { const u_char *p = v; *n = (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static OM_uint32 _gssapi_msg_order_check(void *order, uint32_t n) { return 0; }
static OM_uint32 _gssapi_verify_pad(gss_buffer_t b, size_t len, size_t *pad) { *pad = 1; return ((u_char *)b->value)[len - 1] == 1 ? 0 : GSS_S_BAD_MECH; }

#define ROKEN_LIB_FUNCTION
#define ROKEN_LIB_CALL
#include "../../lib/roken/ct.c"
#include "../../lib/gssapi/krb5/arcfour.c"

static int failures;
static void expect(int ok, const char *what)
{
	printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
	failures += !ok;
}

int main(void)
{
	u_char bytes[16] = "0123456789abcde";
	krb5_keyblock key = {KRB5_ENCTYPE_ARCFOUR_HMAC_MD5, {16, bytes}};
	int32_t sequence = 7;
	__typeof__(*(gsskrb5_ctx)0) sender = {LOCAL, 0, &sequence}, receiver = {0, 0, &sequence};
	gss_buffer_desc message = {5, "hello"}, other = {5, "jello"}, token, out;
	OM_uint32 minor;

	_gssapi_get_mic_arcfour(&minor, &sender, NULL, 0, &message, &token, &key);
#define VERIFY(m) _gssapi_verify_mic_arcfour(&minor, &receiver, NULL, m, &token, NULL, &key, "\x01\x01")
	expect(VERIFY(&message) == GSS_S_COMPLETE, "a genuine MIC is accepted");
	expect(VERIFY(&other) == GSS_S_BAD_MIC, "a MIC of another message is refused");
	((u_char *)token.value)[token.length - 1] ^= 1;
	expect(VERIFY(&message) == GSS_S_BAD_MIC, "a MIC with a changed checksum is refused");
	free(token.value);

	for (int seal = 0; seal < 2; ++seal) {
		_gssapi_wrap_arcfour(&minor, &sender, NULL, seal, 0, &message, NULL, &token, &key);
#define UNWRAP() _gssapi_unwrap_arcfour(&minor, &receiver, NULL, &token, &out, NULL, NULL, &key)
		OM_uint32 ret = UNWRAP();
		expect(ret == GSS_S_COMPLETE && out.length == 5 && memcmp(out.value, "hello", 5) == 0, seal ? "a genuine encrypted message is accepted" : "a genuine signed message is accepted");
		if (ret == GSS_S_COMPLETE) free(out.value);
		((u_char *)token.value)[token.length - 6] ^= 1;
		ret = UNWRAP();
		expect(ret == GSS_S_BAD_MIC, seal ? "a changed encrypted message is refused" : "a changed signed message is refused");
		if (ret == GSS_S_COMPLETE) free(out.value);
		free(token.value);
	}
	return failures != 0;
}
