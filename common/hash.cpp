#include "hash.h"
#include <cstring>
#ifdef _WIN32
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif

unsigned int hash_length_for_algo(int hashAlgo)
{
	switch (hashAlgo) 
	{
	case DIGEST_ALGO_SHA256:
		return DIGEST_ALGO_SHA256_LEN;
	case DIGEST_ALGO_SHA384:
		return DIGEST_ALGO_SHA384_LEN;
	case DIGEST_ALGO_SHA512:
		return DIGEST_ALGO_SHA512_LEN;
	default:
		return 0;
	}
}

size_t hash_length_for_algoheader(int hashAlgo)
{
	switch (hashAlgo) 
	{
	case DIGEST_ALGO_SHA256:
		return DIGEST_ALGO_SHA256_HEAD_LEN;
	case DIGEST_ALGO_SHA384:
		return DIGEST_ALGO_SHA384_HEAD_LEN;
	case DIGEST_ALGO_SHA512:
		return DIGEST_ALGO_SHA512_HEAD_LEN;
	default:
		return 0;
	}
}

const unsigned char* hash_header_for_algo(int hashAlgo)
{
	switch (hashAlgo) 
	{
		case DIGEST_ALGO_SHA256:
			return DIGEST_ALGO_SHA256_HEAD;
		case DIGEST_ALGO_SHA384:
			return DIGEST_ALGO_SHA384_HEAD;
		case DIGEST_ALGO_SHA512:
			return DIGEST_ALGO_SHA512_HEAD;
		default:
			return nullptr;
	}
}


unsigned int algo2str(const char *hash_algo)
{
   if (hash_algo == nullptr)
      return 0;
   if (!strcasecmp(hash_algo, "SHA256") || !strcasecmp(hash_algo, "SHA-256"))
      return DIGEST_ALGO_SHA256;
   if (!strcasecmp(hash_algo, "SHA384") || !strcasecmp(hash_algo, "SHA-384"))
      return DIGEST_ALGO_SHA384;
   if (!strcasecmp(hash_algo, "SHA512") || !strcasecmp(hash_algo, "SHA-512"))
      return DIGEST_ALGO_SHA512;
   return 0;
}
