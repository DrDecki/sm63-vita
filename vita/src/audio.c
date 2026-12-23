#include <port.h>

#define CHANNELS 24
#define OUTPUT_RATE 48000

typedef struct {
	ndspWaveBuf *queue;
	u32 pos, frac, step;
	int format;
	int left, right;
} Channel;

static Channel channels[CHANNELS];
static LightLock lock;
static void (*volatile callback)(void *);
static void *volatile callbackArg;
static bool running;

static void finish(Channel *c)
{
	ndspWaveBuf *b = c->queue;
	c->queue = b->next;
	b->next = NULL;
	b->status = NDSP_WBUF_DONE;
	if (c->queue)
		c->queue->status = NDSP_WBUF_PLAYING;
}

static void mixChannel(Channel *c, s32 *out, int frames)
{
	bool stereo = c->format == NDSP_FORMAT_STEREO_PCM16;
	for (int i = 0; i < frames && c->queue; i++) {
		ndspWaveBuf *b = c->queue;
		const s16 *d = b->data_pcm16;
		u32 at = c->pos, to = at + 1;
		const s16 *n = d;
		if (to >= b->nsamples) {
			if (b->looping) {
				to = 0;
			} else if (b->next) {
				n = b->next->data_pcm16;
				to = 0;
			} else {
				to = at;
			}
		}
		s32 l, r, f = c->frac >> 1;
		if (stereo) {
			l = d[at * 2] + ((n[to * 2] - d[at * 2]) * f >> 15);
			r = d[at * 2 + 1] + ((n[to * 2 + 1] - d[at * 2 + 1]) * f >> 15);
		} else {
			l = r = d[at] + ((n[to] - d[at]) * f >> 15);
		}
		out[i * 2] += l * c->left >> 12;
		out[i * 2 + 1] += r * c->right >> 12;
		c->frac += c->step;
		c->pos += c->frac >> 16;
		c->frac &= 0xFFFF;
		while (c->queue && c->pos >= c->queue->nsamples) {
			c->pos -= c->queue->nsamples;
			if (!c->queue->looping)
				finish(c);
			else if (!c->queue->nsamples)
				break;
		}
	}
}

static void mix(s16 *out, int frames)
{
	static s32 sum[2048];
	memset(sum, 0, frames * 2 * sizeof(s32));
	LightLock_Lock(&lock);
	for (int i = 0; i < CHANNELS; i++)
		if (channels[i].queue)
			mixChannel(&channels[i], sum, frames);
	LightLock_Unlock(&lock);
	for (int i = 0; i < frames * 2; i++)
		out[i] = sum[i] > 32767 ? 32767 : sum[i] < -32768 ? -32768 : sum[i];
	void (*cb)(void *) = callback;
	if (cb)
		cb(callbackArg);
}

Result ndspInit(void)
{
	LightLock_Init(&lock);
	for (int i = 0; i < CHANNELS; i++)
		ndspChnReset(i);
	running = platAudioStart(mix);
	return running ? 0 : -1;
}

void ndspExit(void)
{
	if (running)
		platAudioStop();
	running = false;
}

void ndspSetOutputMode(int mode)
{
	(void)mode;
}

void ndspSetCallback(void (*cb)(void *), void *arg)
{
	callbackArg = arg;
	callback = cb;
}

void ndspChnReset(int id)
{
	ndspChnWaveBufClear(id);
	LightLock_Lock(&lock);
	channels[id] = (Channel){ .step = 65536, .format = NDSP_FORMAT_MONO_PCM16, .left = 4096, .right = 4096 };
	LightLock_Unlock(&lock);
}

void ndspChnSetInterp(int id, int type)
{
	(void)id;
	(void)type;
}

void ndspChnSetRate(int id, float rate)
{
	channels[id].step = (u32)(rate * 65536.0f / OUTPUT_RATE);
}

void ndspChnSetFormat(int id, u16 format)
{
	channels[id].format = format;
}

void ndspChnSetMix(int id, float volume[12])
{
	channels[id].left = (int)(volume[0] * 4096);
	channels[id].right = (int)(volume[1] * 4096);
}

bool ndspChnIsPlaying(int id)
{
	return channels[id].queue != NULL;
}

void ndspChnWaveBufClear(int id)
{
	Channel *c = &channels[id];
	LightLock_Lock(&lock);
	while (c->queue)
		finish(c);
	c->pos = c->frac = 0;
	LightLock_Unlock(&lock);
}

void ndspChnWaveBufAdd(int id, ndspWaveBuf *buf)
{
	Channel *c = &channels[id];
	if (!buf->nsamples || !buf->data_pcm16)
		return;
	LightLock_Lock(&lock);
	buf->next = NULL;
	if (!c->queue) {
		buf->status = NDSP_WBUF_PLAYING;
		c->queue = buf;
		c->pos = c->frac = 0;
	} else {
		ndspWaveBuf *b = c->queue;
		while (b->next)
			b = b->next;
		b->next = buf;
		buf->status = NDSP_WBUF_QUEUED;
	}
	LightLock_Unlock(&lock);
}
