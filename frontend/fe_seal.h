// The seal of a kept score: HMAC-SHA256 with a key of the server, another one for each order. Whoever changes the file
// afterwards does not have it.
#ifndef FE_SEAL_H
#define FE_SEAL_H
#include <stdint.h>
#include <string.h>
#include <string>

inline std::string fe_sha256(const std::string &in)
{
	static const uint32_t K[64] = {
		0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
		0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
		0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
		0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
	uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
	std::string s = in;
	s += (char)0x80;
	while (s.size() % 64 != 56) s += (char)0;
	for (int i = 7; i >= 0; i--) s += (char)((uint64_t)in.size() * 8 >> (i * 8));
	const auto turn = [](uint32_t x, int n) { return x >> n | x << (32 - n); };
	for (size_t p = 0; p < s.size(); p += 64)
	{
		uint32_t w[64], v[8];
		for (int i = 0; i < 16; i++) w[i] = (uint32_t)(uint8_t)s[p + i * 4] << 24 | (uint8_t)s[p + i * 4 + 1] << 16 | (uint8_t)s[p + i * 4 + 2] << 8 | (uint8_t)s[p + i * 4 + 3];
		for (int i = 16; i < 64; i++) w[i] = w[i - 16] + w[i - 7] + (turn(w[i - 15], 7) ^ turn(w[i - 15], 18) ^ w[i - 15] >> 3) + (turn(w[i - 2], 17) ^ turn(w[i - 2], 19) ^ w[i - 2] >> 10);
		memcpy(v, h, sizeof(v));
		for (int i = 0; i < 64; i++)
		{
			const uint32_t a = v[7] + (turn(v[4], 6) ^ turn(v[4], 11) ^ turn(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
			const uint32_t b = (turn(v[0], 2) ^ turn(v[0], 13) ^ turn(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
			for (int k = 7; k > 0; k--) v[k] = v[k - 1];
			v[4] += a;
			v[0] = a + b;
		}
		for (int i = 0; i < 8; i++) h[i] += v[i];
	}
	std::string r;
	for (uint32_t x : h) for (int i = 3; i >= 0; i--) r += (char)(x >> (i * 8));
	return r;
}

// in hex, as it is written in the file
inline std::string fe_seal(std::string key, const std::string &text)
{
	if (key.size() > 64) key = fe_sha256(key);
	key.resize(64);
	std::string in = key, out = key;
	for (char &c : in) c ^= 0x36;
	for (char &c : out) c ^= 0x5c;
	std::string r;
	for (char c : fe_sha256(out + fe_sha256(in + text))) { r += "0123456789abcdef"[(uint8_t)c >> 4]; r += "0123456789abcdef"[c & 15]; }
	return r;
}

#endif
