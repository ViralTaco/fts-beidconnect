#include <stdio.h>
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <memory.h>
#include "asn1.hpp"
#include "log.hpp"
#include "util.h"
#include <stdarg.h>
#include <sstream>

//char* oid2str(unsigned char* p_data, size_t l_data)
//{
//    static char oidstr[128] = "";
//
//    unsigned int oid[20];
//    size_t oidLen = 20;
//    //memset(oidstr, 0, 128);
//    asn1_dec_oid(p_data, l_data, oid, &oidLen);
//
//    for (size_t i = 0; i < oidLen && strlen(oidstr) < 110; i++) {
//        if (i == 0)
//            snprintf(oidstr, 128, "%d", oid[i]);
//        else
//            snprintf(oidstr, 128, "%s.%d", oidstr, oid[i]);
//    }
//    //   strcat(oidstr, "\"");
//    return oidstr;
//}
std::string oid2str(unsigned char* p_data, size_t l_data)
{
	std::stringstream ss;
	unsigned int oid[20];
	size_t oidLen = 20;
	asn1_dec_oid(p_data, l_data, oid, &oidLen);
	for (size_t i = 0; i < oidLen; i++) {
		if (i == 0)
			ss << oid[i];
		else
			ss << "." << oid[i];
	}
	return ss.str();
}

//char* bitstring2str(unsigned char* p_data, int l_data)
//{
//	static char str[33];
//	unsigned int value = 0;
//	memset(str, 0, sizeof(str));
//	value = asn_bitstring2ui(p_data, l_data);
//
//	int i = 31;
//	int isFirstBitSet = 0;
//	while (i--) {
//		int b = value & (1 << i);
//		if (b)
//			isFirstBitSet = 1;
//		if (isFirstBitSet)
//			strcat(str, (b) ? "1" : "0");
//	}
//	return str;
//}

/* e.g. path = "\1\1\2" */
/* skips a number of items */
/* e.g. path = "\1\1\2" */
/* Parse one TLV header starting at offset *pos within [0, total_len). */
static int parse_tlv_header(const unsigned char* content,
                            size_t total_len,
                            size_t pos,
                            unsigned int* out_classtag,
                            unsigned int* out_type,
                            unsigned int* out_tagnum,
                            size_t* out_data_pos,
                            size_t* out_data_len,
                            size_t* out_next_pos)
{
	if (content == nullptr || pos >= total_len)
		return E_ASN_INCOMPLETE;

	unsigned int classtag = content[pos] & CLASS_MASK;
	unsigned int type = content[pos] & TYPE_MASK;
	unsigned int tagnum = content[pos] & TAG_MASK;
	pos++;

	if (tagnum == TAG_MASK)
	{
		tagnum = 0;
		unsigned int l_tag = 0;
		unsigned char b = 0;
		do
		{
			if (pos >= total_len)
				return E_ASN_INCOMPLETE;
			l_tag++;
			if (l_tag > 4)
				return E_ASN_TAG_LEN;
			b = content[pos++];
			tagnum = (tagnum << 7) | (b & LEN_MASK);
		} while (b & EXT_LEN);
	}

	if (pos >= total_len)
		return E_ASN_INCOMPLETE;

	unsigned int len_byte = content[pos++];
	size_t data_len = 0;
	if (len_byte & EXT_LEN)
	{
		unsigned int l_len = len_byte & LEN_MASK;
		if (l_len == 0 || l_len > 4)
			return E_ASN_BAD_LEN;
		if (l_len > total_len - pos)
			return E_ASN_INCOMPLETE;
		for (unsigned int j = 0; j < l_len; j++)
		{
			data_len = (data_len << 8) | content[pos++];
		}
	}
	else
	{
		data_len = len_byte;
	}

	if (data_len > total_len - pos)
		return E_ASN_INCOMPLETE;

	*out_classtag = classtag;
	*out_type = type;
	*out_tagnum = tagnum;
	*out_data_pos = pos;
	*out_data_len = data_len;
	*out_next_pos = pos + data_len;
	return 0;
}

/* skips a number of items */
int skip_item(unsigned char* in, size_t l_in, unsigned int n, unsigned char** out, size_t* l_out)
{
	if (in == nullptr || out == nullptr || l_out == nullptr)
		return E_ASN_INVALID;

	size_t pos = 0;
	for (unsigned int i = 1; i < n; i++)
	{
		if (pos >= l_in)
			return E_ASN_ITEM_NOT_FOUND;

		unsigned int classtag = 0, type = 0, tagnum = 0;
		size_t data_pos = 0, data_len = 0, next_pos = 0;
		int ret = parse_tlv_header(in, l_in, pos, &classtag, &type, &tagnum, &data_pos, &data_len, &next_pos);
		if (ret != 0)
			return ret;

		pos = next_pos;
	}

	if (pos >= l_in)
		return E_ASN_ITEM_NOT_FOUND;

	*out = in + pos;
	*l_out = l_in - pos;
	return 0;
}


int asn1_get_item(const unsigned char* content, size_t len, const char* path, ASN1_ITEM* item)
{
	if (item == nullptr)
		return E_ASN_INVALID;
	memset(item, 0, sizeof(ASN1_ITEM));

	if (content == nullptr || len == 0 || path == nullptr)
		return E_ASN_INVALID;

	unsigned int classtag = 0;
	unsigned int type = 0;
	unsigned int tag = 0;
	unsigned char* p = const_cast<unsigned char*>(content);
	size_t l = len;
	size_t l_data = 0;
	const unsigned char* P = reinterpret_cast<const unsigned char*>(path);

	for (; *P; P++)
	{
		int ret = skip_item(p, l, *P, &p, &l);
		if (ret)
			return ret;

		/* check if we are decoding inside a BIT STRING: skip zero unused-bits byte */
		if ((tag == 0x03) && (l > 0) && (*p == 0) && (*(P + 1) != 0))
		{
			p++;
			l--;
		}

		size_t data_pos = 0, next_pos = 0;
		ret = parse_tlv_header(p, l, 0, &classtag, &type, &tag, &data_pos, &l_data, &next_pos);
		if (ret)
			return ret;

		item->p_raw = p;
		item->l_raw = next_pos;
		p = p + data_pos;
		l = l_data;
	}

	/* p_data points to element itself after length encoding, not the tag */
	item->p_data = p;
	item->l_data = l;
	/* construct tag: bit 1 and 2 for class, bit 3 for primitive or structured and tagnumber from bit 4-32 = 29 bits */
	item->tag = (classtag >> 6) | (type >> 3) | (tag << 3);

	return 0;
}


//preliminary version to find items with particular TAG in linear list of ASN1 items
int asn1_find_item(const unsigned char* content, size_t len, unsigned int findtag, ASN1_ITEM* item)
{
	if (item == nullptr)
		return E_ASN_INVALID;
	memset(item, 0, sizeof(ASN1_ITEM));

	if (content == nullptr || len == 0)
		return E_ASN_ITEM_NOT_FOUND;

	size_t pos = 0;
	while (pos < len)
	{
		unsigned int classtag = 0, type = 0, tagnum = 0;
		size_t data_pos = 0, data_len = 0, next_pos = 0;
		int ret = parse_tlv_header(content, len, pos, &classtag, &type, &tagnum, &data_pos, &data_len, &next_pos);
		if (ret != 0)
			return ret;

		unsigned int tag = (classtag >> 6) | (type >> 3) | (tagnum << 3);
		if (findtag == tag)
		{
			item->p_raw = const_cast<unsigned char*>(content + pos);
			item->l_raw = next_pos - pos;
			item->p_data = const_cast<unsigned char*>(content + data_pos);
			item->l_data = data_len;
			item->tag = findtag;
			return 0;
		}

		pos = next_pos;
	}

	return E_ASN_ITEM_NOT_FOUND;
}


int asn1_find_item_simple(const unsigned char* content, size_t len, unsigned int findtag, ASN1_ITEM* item)
{
	if (item == nullptr)
		return E_ASN_INVALID;
	memset(item, 0, sizeof(ASN1_ITEM));

	if (content == nullptr || len == 0)
		return E_ASN_ITEM_NOT_FOUND;

	size_t pos = 0;
	while (pos < len)
	{
		unsigned int tag = content[pos++];
		if (pos >= len)
			return E_ASN_INCOMPLETE;

		unsigned int len_byte = content[pos++];
		size_t data_len = 0;
		if (len_byte & EXT_LEN)
		{
			unsigned int l_len = len_byte & LEN_MASK;
			if (l_len == 0 || l_len > 4)
				return E_ASN_BAD_LEN;
			if (l_len > len - pos)
				return E_ASN_INCOMPLETE;
			for (unsigned int j = 0; j < l_len; j++)
			{
				data_len = (data_len << 8) | content[pos++];
			}
		}
		else
		{
			data_len = len_byte;
		}

		if (data_len > len - pos)
			return E_ASN_INCOMPLETE;

		if (findtag == tag)
		{
			item->p_data = const_cast<unsigned char*>(content + pos);
			item->l_data = data_len;
			item->tag = findtag;
			return 0;
		}

		pos += data_len;
	}

	return E_ASN_ITEM_NOT_FOUND;
}



/* decode asn1 oid to array of numbers */
int asn1_dec_oid(unsigned char* p_data,
	size_t           l_data,
	unsigned int* oid,
	size_t* l_oid)
{
	if (l_oid == nullptr)
		return E_ASN_INVALID;

	size_t maxOidLen = *l_oid;
	*l_oid = 0;

	if (p_data == nullptr || oid == nullptr || l_data == 0 || maxOidLen == 0)
		return 0;

	int len = 0;
	unsigned int id = 0;
	bool in_subid = false;

	while (l_data > 0 && *l_oid < maxOidLen)
	{
		unsigned char b = *p_data++;
		l_data--;

		if (id > (UINT_MAX >> 7))
			return E_ASN_INVALID;

		id = (id << 7) | (b & 0x7f);
		in_subid = true;

		if ((b & 0x80) == 0)
		{
			in_subid = false;
			if (len == 0)
			{
				if (maxOidLen - *l_oid < 2)
					break;
				// X.690 section 8.19.4: arc 2 covers values >= 80
				unsigned int first = (id >= 80) ? 2u : (id / 40u);
				unsigned int second = id - (first * 40u);
				*oid++ = first;
				(*l_oid)++;
				len++;
				*oid++ = second;
				(*l_oid)++;
				len++;
			}
			else
			{
				*oid++ = id;
				(*l_oid)++;
				len++;
			}
			id = 0;
		}
	}

	if (in_subid)
		return E_ASN_INCOMPLETE;

	return len;
}

unsigned int asn_bitstring2ui(unsigned char* in, size_t l_in)
{
	if (in == nullptr || l_in <= 1)
		// null, empty, or only unused-bits byte present
		return 0;

	unsigned int bits = 0;
	unsigned int unused_bits = in[0];
	unsigned char* p = in + 1;
	size_t nbytes = l_in - 1;
	if (nbytes > sizeof(unsigned int))
		nbytes = sizeof(unsigned int);

	// put first bit (most left bit of first asn1 byte) in LSB of flags (unsigned int)
	for (size_t i = 0; i < nbytes; p++, i++)
	{
		unsigned int min_bit = (i == (l_in - 2) && unused_bits < 8) ? unused_bits : 0;
		for (int j = 7; j >= static_cast<int>(min_bit); j--)
		{
			unsigned int shift = static_cast<unsigned int>((7 - j) + (i * 8));
			if (shift >= (sizeof(unsigned int) * 8))
				return bits;
			bits |= (static_cast<unsigned int>((*p >> j) & 0x01) << shift);
		}
	}
	return bits;
}

void asn_decode_dn(unsigned char* in, unsigned int l_in, char* dn_keys[], char* dn_values[])
{

}

int asn_compare_dn(char* dn1[][2], char* dn2[][2])
{
#define DN_KEY_OID  0
#define DN_VALUE    1

	for (int i = 0; ; i++) {

		if ((dn1[i][DN_KEY_OID] == 0) ^ (dn2[i][DN_KEY_OID] == 0))
			return -1; //diff in dn components
		if ((dn1[i][DN_KEY_OID] == 0) && (dn2[i][DN_KEY_OID] == 0))
			return 0;  //end of both dn's

		for (int j = 0; ; j++) {

			if (dn2[j][DN_KEY_OID] == 0)
				return -1; //reached end of dn2 without oid found that we were looking for

			if (strcmp(dn1[i][DN_KEY_OID], dn2[j][DN_KEY_OID]) != 0)
				continue;   //this is not the key we want to compare
			if (strcmp(dn1[i][DN_VALUE], dn2[j][DN_VALUE]) != 0)
				return -1;   //value is different, dn's are not equal
			else
				break; //continue with next key component of dn
		}
	}
	return -1;
}

int asn_compare_items(ASN1_ITEM* item1, ASN1_ITEM* item2)
{
	//get all childs from item1
	//is there an child in item2 that has the same values as item1
	if (item1->l_data != item2->l_data)
		return -1;
	if (memcmp(item1->p_data, item2->p_data, item1->l_data) != 0)
		return -1;

	return 0;
}

#define MAX_OID_STR_SIZE 1024
#define MAX_OID_SIZE  32

#define OID_TABLE {  {"2.5.4.3", "/CN"}, \
{"2.5.4.5", "/SN"}, \
{"2.5.4.6", "/C"}, \
{"2.5.4.7", "/L"}, \
{"2.5.4.8", "/ST"}, \
{"2.5.4.10", "/O"}, \
{"2.5.4.11", "/OU"}, \
{"2.5.4.12", "/T"}, \
{"2.5.4.13", "/D"}, \
{"1.2.840.113549.1.9.1", "/Email"}, \
{"0.2.262.1.10.7.20", "/ND"}, \
{"1.2.840.113549.1.1.1", "RSA encryption"}, \
{ NULL, NULL } }

/* convert oid to readable string */
const std::string oid2PrintableStr(unsigned char* oid, size_t l_oid)
{
	//int l_str = 128;
	int i;
	T_OID* p_entry = NULL;
	T_OID p_oid_table[] = OID_TABLE;

	if (l_oid == 0)
	{
		//l_str = 0;
		return ("???");
	}

	std::string oidstr = oid2str(oid, l_oid);

	/* if dotted id in table => translate to short form "/C" */
	p_entry = &p_oid_table[0];
	for (i = 0; p_entry->dotid; p_entry = &p_oid_table[++i])
	{
		if (strcmp(p_entry->dotid, oidstr.c_str()) == 0)
		{
			//if (l_str < strlen(p_entry->str))
			//   return(oidstr);
			//strcpy(oidstr, p_entry->str);
			//break;
			return (p_entry->str);
		}
	}

	return(oidstr);
}

/* convert asn1 encoded DN to printable string according to table of DN items defined here */
int get_printable_dn(ASN1_ITEM* p_dn,   //I: points to the DN struct
	char** pp_dn, //O: contains printable DN
	size_t* p_l_dn) //O: length of pp_dn
{
	if (p_dn == nullptr || p_dn->tag != ASN_SEQUENCE)
		return E_ASN_ITEM_NOT_FOUND;

	int ret = 0;
	unsigned char path[3] = { 1, 0, 0 };
	char* p_buf = nullptr;
	size_t l_buf = 0;
	size_t ofs = 0;
	ASN1_ITEM setitem;
	ASN1_ITEM item;
	char abrv[MAX_OID_STR_SIZE];
	size_t l_abrv = 0;

	// look for SET elements inside the SEQUENCE
	for (unsigned int n = 1; n <= 255; n++)
	{
		path[0] = static_cast<unsigned char>(n);
		path[1] = 0;

		ret = asn1_get_item(p_dn->p_data, p_dn->l_data, reinterpret_cast<const char*>(path), &setitem);
		if (ret)
			break;

		if (setitem.tag != ASN_SET)
		{
			free(p_buf);
			return E_ASN_BAD_TAG;
		}

		for (unsigned int i = 1; i <= 255; i++)
		{
			path[0] = static_cast<unsigned char>(i);
			path[1] = 0;
			ret = asn1_get_item(setitem.p_data, setitem.l_data, reinterpret_cast<const char*>(path), &item);
			if (ret)
				break;
			if (item.tag == ASN_SEQUENCE)
			{
				path[1] = 1;
				path[2] = 0;
				ret = asn1_get_item(setitem.p_data, setitem.l_data, reinterpret_cast<const char*>(path), &item);
				if (ret)
					break;
				else if (item.tag != ASN_OID)
					continue;

				std::string abrv_str = oid2PrintableStr(item.p_data, item.l_data);
				snprintf(abrv, sizeof(abrv), "%s", abrv_str.c_str());
				l_abrv = strlen(abrv);

				path[1] = 2;
				path[2] = 0;
				ret = asn1_get_item(setitem.p_data, setitem.l_data, reinterpret_cast<const char*>(path), &item);
				if (ret)
					continue;

				/* construct this: '/C=BE /CN="Vital Schonkeren" ...' */
				bool has_space = (memchr(item.p_data, ' ', item.l_data) != nullptr);
				size_t extra = has_space ? 4 : 2;
				size_t new_l_buf = l_buf + l_abrv + extra + item.l_data;
				char* new_buf = static_cast<char*>(realloc(p_buf, new_l_buf));
				if (new_buf == nullptr)
				{
					free(p_buf);
					return E_ASN_ALLOC;
				}
				p_buf = new_buf;
				l_buf = new_l_buf;

				memcpy(p_buf + ofs, abrv, l_abrv);
				ofs += l_abrv;
				if (has_space)
				{
					memcpy(p_buf + ofs, "=\"", 2);
					ofs += 2;
					memcpy(p_buf + ofs, item.p_data, item.l_data);
					ofs += item.l_data;
					memcpy(p_buf + ofs, "\" ", 2);
					ofs += 2;
				}
				else
				{
					p_buf[ofs++] = '=';
					memcpy(p_buf + ofs, item.p_data, item.l_data);
					ofs += item.l_data;
					p_buf[ofs++] = ' ';
				}
			}
		}
	}

	if (l_buf > 0 && p_buf != nullptr)
	{
		p_buf[l_buf - 1] = 0;
	}

	if (pp_dn && p_l_dn)
	{
		*pp_dn = p_buf;
		*p_l_dn = (l_buf > 0) ? (l_buf - 1) : 0;  /* the last byte was reserved for a space */
	}
	else
	{
		free(p_buf);
	}

	return 0;
}

int asn1_add_item(ASN1_LIST* list, unsigned int tag, unsigned char* p_data, size_t l_data, unsigned int nsubitems)
{
	if (list == nullptr)
		return E_ASN_LIST;

	/* allocate more mem if necessary */
	if (list->size == list->nitems)
	{
		struct ASN1_ITEM* new_items = static_cast<struct ASN1_ITEM*>(
			realloc(list->item, (list->size + 10) * sizeof(ASN1_ITEM)));
		if (new_items == nullptr)
			return E_ASN_ALLOC;
		list->item = new_items;
		list->size += 10;
	}

	/* add element */
	ASN1_ITEM& dst = list->item[list->nitems];
	dst.tag = tag;
	dst.p_data = p_data;
	dst.l_data = l_data;
	dst.nsubitems = nsubitems;
	dst.p_raw = nullptr;
	dst.l_raw = 0;

	list->nitems += 1;

	return 0;
}


void asn_clear_list(ASN1_LIST* list)
{
	if (list == nullptr)
		return;
	if (list->item != nullptr)
		free(list->item);
	list->item = nullptr;
	list->nitems = 0;
	list->size = 0;
}


int asn1_encode_list(ASN1_LIST* list, unsigned char* buf, size_t* l_buf)
{
	if (list == nullptr || buf == nullptr || l_buf == nullptr)
		return E_ASN_LIST;

	int ret = 0;
	size_t l_max = *l_buf;
	size_t written = 0;
	*l_buf = 0;

	for (unsigned int i = 0; i < list->nitems; i++)
	{
		const ASN1_ITEM& item = list->item[i];
		/* calculate tag */
		unsigned int classtag = (item.tag & 0x3) << 6;
		unsigned int type = (item.tag & 0x4) << 3;
		unsigned int tagnum = (item.tag & ~0x7) >> 3;

		if (tagnum == 0xFFFFF)
		{
			// experimental sept 2015 to encode ASN_ANY
			if (item.l_data > l_max - written)
				return E_ASN_OUTBUF_TOO_SMALL;
			if (item.l_data > 0)
				memcpy(buf + written, item.p_data, item.l_data);
			written += item.l_data;
			continue;
		}
		if (tagnum >= 0x1F)
			return E_ASN_EXTENDED_TAG;

		/* calculate length */
		size_t len = 0;
		unsigned int nsubitems = 0;
		ret = get_item_length(list, i, &len, &nsubitems);
		if (ret)
			return ret;

		if (len >= 0xFFFFFFFF)
			return E_ASN_BAD_LEN;

		unsigned char len_header[5];
		size_t len_header_size = 0;
		if (len <= 0x7F)
		{
			len_header[len_header_size++] = static_cast<unsigned char>(len);
		}
		else
		{
			unsigned char lenbytes = 0;
			size_t tmp = len;
			while (tmp)
			{
				lenbytes++;
				tmp >>= 8;
			}
			len_header[len_header_size++] = static_cast<unsigned char>(0x80 + lenbytes);
			for (int j = lenbytes - 1; j >= 0; j--)
			{
				len_header[len_header_size++] = static_cast<unsigned char>((len >> (j * 8)) & 0xFF);
			}
		}

		/* verify tag + length + own data fit before writing anything */
		size_t needed = 1 + len_header_size + item.l_data;
		if (needed > l_max - written)
			return E_ASN_OUTBUF_TOO_SMALL;

		buf[written++] = static_cast<unsigned char>(classtag | type | tagnum);
		memcpy(buf + written, len_header, len_header_size);
		written += len_header_size;

		if (item.l_data > 0 && item.p_data != nullptr)
		{
			memcpy(buf + written, item.p_data, item.l_data);
			written += item.l_data;
		}
	}

	*l_buf = written;
	return 0;
}

int get_item_length(ASN1_LIST* list, unsigned int n, size_t* l, unsigned int* nsubitems)
{
	if (list == nullptr || l == nullptr || nsubitems == nullptr)
		return E_ASN_LIST;

	*nsubitems = 0;

	if (n >= list->nitems)
		return E_ASN_LIST;

	int ret = 0;
	ASN1_ITEM* item = &list->item[n];
	*l = item->l_data;

	// if there are children here, we search recursively and add extra bytes for length and tag
	for (unsigned int i = 1; i <= item->nsubitems; i++)
	{
		unsigned int child_idx = n + i + *nsubitems;
		if (child_idx >= list->nitems)
			return E_ASN_LIST;

		size_t len = 0;
		unsigned int nsubs = 0;
		ret = get_item_length(list, child_idx, &len, &nsubs);
		if (ret)
			return ret;
		*l += len;

		// for ASN_ANY no tag nor length bytes are added
		if (list->item[child_idx].tag == ASN_ANY)
			continue;

		*nsubitems += nsubs;

		unsigned int lenbytes = 0;
		if (len >= 0xFFFFFFFF)
			return E_ASN_BAD_LEN;
		else if (len <= 0x7F)
			lenbytes = 1;       /* short form */
		else
		{
			lenbytes = 1;   // first byte = 0x80 + lenbytes
			while (len) {
				lenbytes++;
				len = len >> 8;
			}
		}

		/* add length length bytes */
		*l += lenbytes;
		/* tag 1 byte for now */
		*l += 1;
	}

	*nsubitems += item->nsubitems;

	return 0;
}
