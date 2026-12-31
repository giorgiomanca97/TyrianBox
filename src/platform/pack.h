// TyrianBox: packs the pictures of a recording (see "record" in giga.cpp) in the block format of LZ4.
//
// LZ4 replaces what it has seen before by the distance to it. Searching for that would take too long
// here. But in a game, most of a picture was in the last one too, a few pixels away, and all of a
// layer moves by the same way. So this only tries the distances that worked last.

#ifndef PACK_H
#define PACK_H

#include <stdint.h>
#include <string.h>

enum { PACK_DISTANCES = 4, PACK_FARTHEST = 65535 };

static inline uint32_t packLoad(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

static inline uint8_t *packLength(uint8_t *to, int length)
{
	for (; length >= 255; length -= 255)
		*to++ = 255;
	*to++ = length;
	return to;
}

static uint8_t *packPart(uint8_t *to, const uint8_t *literals, int count, int distance, int length)
{
	uint8_t *token = to++;
	*token = (count < 15 ? count : 15) << 4;
	if (count >= 15)
		to = packLength(to, count - 15);
	memcpy(to, literals, count);
	to += count;
	if (length > 0)
	{
		*to++ = distance;
		*to++ = distance >> 8;
		*token |= length - 4 < 15 ? length - 4 : 15;
		if (length - 4 >= 15)
			to = packLength(to, length - 4 - 15);
	}
	return to;
}

enum { PACK_MOST = 64000 + 64000 / 255 + 16 };  // that a picture can become

// `before` is the last picture, or NULL. It becomes this one on the way, as soon as nothing can refer
// to that part any more. Both are in the processor's cache then, and going through the large memory
// once more would take longer than all the rest. `width` is that of a line. Returns the packed size.
static int __attribute__((optimize("O3"), unused)) pack(const uint8_t *data, int size, uint8_t *before, int width, uint8_t *to)
{
	int distances[PACK_DISTANCES] = { size, size + width, 1, size + 2 * width };
	uint8_t *const start = to;
	const int end = size - 12;  // the format wants the last bytes as they are
	int at = 0, from = 0, replaced = 0;
	while (at < end)
	{
		const uint32_t here = packLoad(data + at);
		int best = 0, bestLength = 0;
		for (int i = 0; i < PACK_DISTANCES; i++)
		{
			const int distance = distances[i];
			const uint8_t *was = data + at - distance;
			int most = size - 5 - at;
			if (distance > at)
			{
				if (before == NULL || distance > PACK_FARTHEST || distance > at + size)
					continue;
				was = before + (size + at - distance);
				if (most > distance - at)
					most = distance - at;  // to the end of the last picture
			}
			if (packLoad(was) != here || most < 4)
				continue;
			int length = 4;
			while (length + 4 <= most && packLoad(data + at + length) == packLoad(was + length))
				length += 4;
			while (length < most && data[at + length] == was[length])
				length++;
			if (length > bestLength)
				best = i, bestLength = length;
			if (length >= 16)
				break;
		}
		if (bestLength == 0)
		{
			at += 4;  // looking at every pixel saves another 6%, but takes nearly twice as long
			continue;
		}
		const int distance = distances[best];
		to = packPart(to, data + from, at - from, distance, bestLength);
		at += bestLength;
		from = at;
		for (; best > 0; best--)
			distances[best] = distances[best - 1];
		distances[0] = distance;

		const int safe = (at - (PACK_FARTHEST - size)) & ~31;
		if (before != NULL && safe - replaced >= 1024)
		{
			memcpy(before + replaced, data + replaced, safe - replaced);
			replaced = safe;
		}
	}
	if (before != NULL)
		memcpy(before + replaced, data + replaced, size - replaced);
	return packPart(to, data + from, size - from, 0, 0) - start;
}

#endif
