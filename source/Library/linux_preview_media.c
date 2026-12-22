/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1.
 * Keep conversion, timekeeping and all FFmpeg state in dopus-preview. */
#include <unistd.h>
#include <sys/stat.h>
#include <math.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/time.h>
#include <libswscale/swscale.h>
#include "linux_preview_wire.h"

typedef struct
{
	AVIOContext *io;
	AVFormatContext *format;
	AVCodecContext *decoder;
	AVStream *stream;
	AVFrame *picture;
	AVPacket *packet;
	struct SwsContext *scale;
	unsigned char *argb;
	PreviewWire *wire;
	PreviewFrame *out;
	int turn, step, displayed;
	int64_t start, target, previous, clock;
} Movie;

static const AVRational milliseconds = {1, 1000};

static int input_read(void *ctx, uint8_t *bytes, int len)
{
	ssize_t n = read(*(int *)ctx, bytes, len);
	if (n < 0)
		return AVERROR(errno);
	return n ? (int)n : AVERROR_EOF;
}

static int64_t input_seek(void *ctx, int64_t position, int mode)
{
	int fd = *(int *)ctx;
	mode &= ~AVSEEK_FORCE;
	if (mode == AVSEEK_SIZE)
	{
		struct stat st;
		return fstat(fd, &st) ? AVERROR(errno) : st.st_size;
	}
	off_t offset = lseek(fd, position, mode);
	return offset < 0 ? AVERROR(errno) : offset;
}

/* A selected file cannot send the previewer to a URL, a playlist segment
   or another local file. The only input is the descriptor checked by main. */
static int deny_open(AVFormatContext *s, AVIOContext **io, const char *url, int flags, AVDictionary **options)
{
	(void)s;
	(void)io;
	(void)url;
	(void)flags;
	(void)options;
	return AVERROR(EPERM);
}

static int input_open(Movie *m, int *fd)
{
	uint8_t *buffer = av_malloc(32768);
	if (!buffer)
		return 0;
	m->io = avio_alloc_context(buffer, 32768, 0, fd, input_read, NULL, input_seek);
	if (!m->io)
	{
		av_free(buffer);
		return 0;
	}
	AVFormatContext *f = m->format = avformat_alloc_context();
	if (!f)
		return 0;
	f->pb = m->io;
	f->flags |= AVFMT_FLAG_CUSTOM_IO;
	f->io_open = deny_open;
	f->max_streams = 64;
	f->probesize = 2 * 1024 * 1024;
	f->max_analyze_duration = 2 * AV_TIME_BASE;
	AVDictionary *options = NULL;
	av_dict_set(&options, "protocol_whitelist", "", 0);
	av_dict_set(&options,
				"format_whitelist",
				"mov,mp4,m4a,3gp,3g2,mj2,matroska,webm,mpeg,mpegvideo,mpegts,avi,flv,ogg,asf,dv,hevc,"
				"h264,av1,rm,mxf,vc1,ivf,vob,yuv4mpegpipe,flc,smk,h263,obu,m4v,mjpeg",
				0);
	int result = avformat_open_input(&m->format, NULL, NULL, &options);
	av_dict_free(&options);
	if (result < 0)
		return 0;
	for (unsigned i = 0; i < f->nb_streams; ++i)
		if (f->streams[i]->codecpar->codec_type != AVMEDIA_TYPE_VIDEO)
			f->streams[i]->discard = AVDISCARD_ALL;
	return avformat_find_stream_info(f, NULL) >= 0;
}

static const char *codec_name(enum AVCodecID id)
{
	switch (id)
	{
	case AV_CODEC_ID_H264:
		return "H.264";
	case AV_CODEC_ID_HEVC:
		return "HEVC";
	case AV_CODEC_ID_AV1:
		return "AV1";
	case AV_CODEC_ID_VP9:
		return "VP9";
	case AV_CODEC_ID_VP8:
		return "VP8";
	default:
		return avcodec_get_name(id);
	}
}

/* Clockwise quarter turns in the container's display matrix. */
static int rotation(AVStream *stream)
{
#if LIBAVFORMAT_VERSION_INT >= AV_VERSION_INT(60, 16, 100)
	const AVCodecParameters *p = stream->codecpar;
	const AVPacketSideData *side =
		av_packet_side_data_get(p->coded_side_data, p->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX);
	if (!side || side->size < 9 * sizeof(int32_t))
		return 0;
	const uint8_t *data = side->data;
#else
	size_t size = 0;
	const uint8_t *data = av_stream_get_side_data(stream, AV_PKT_DATA_DISPLAYMATRIX, &size);
	if (!data || size < 9 * sizeof(int32_t))
		return 0;
#endif
	double angle = av_display_rotation_get((const int32_t *)data);
	return isfinite(angle) ? ((int)lround(-angle / 90) + 4) % 4 : 0;
}

static void describe(Movie *m)
{
	PreviewFrame *out = m->out;
	AVStream *s = m->stream;
	const AVCodecParameters *p = s->codecpar;
	m->start = s->start_time;
	m->turn = rotation(s);
	out->source_width = m->turn % 2 ? p->height : p->width;
	out->source_height = m->turn % 2 ? p->width : p->height;
	snprintf(out->codec, sizeof(out->codec), "%s", codec_name(p->codec_id));
	if (s->duration > 0)
		out->duration_ms = av_rescale_q(s->duration, s->time_base, milliseconds);
	else if (m->format->duration > 0)
		out->duration_ms = m->format->duration / 1000;
	if (p->bit_rate > 0)
		out->bitrate = p->bit_rate;
	else if (m->format->bit_rate > 0)
	{
		out->bitrate = m->format->bit_rate;
		out->total_bitrate = 1;
	}
	AVRational fps = av_guess_frame_rate(m->format, s, NULL);
	double rate = av_q2d(fps);
	m->step = (rate >= 1 && rate <= 1000) ? (int)lround(1000 / rate) : 40;
	if (m->wire->initial)
		preview_publish(m->wire, out);
}

static int open_video(Movie *m)
{
	const AVCodec *codec = NULL;
	int index = av_find_best_stream(m->format, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
	if (index < 0)
		return 0;
	m->stream = m->format->streams[index];
	describe(m);
	m->decoder = avcodec_alloc_context3(codec);
	m->packet = av_packet_alloc();
	m->picture = av_frame_alloc();
	m->argb = av_malloc(preview_stride(m->wire) + AV_INPUT_BUFFER_PADDING_SIZE);
	if (!m->decoder || !m->packet || !m->picture || !m->argb)
		return 0;
	if (avcodec_parameters_to_context(m->decoder, m->stream->codecpar) < 0)
		return 0;
	m->decoder->thread_count = 1;
	m->decoder->max_pixels = 8192 * 4320;
	return avcodec_open2(m->decoder, codec, NULL) == 0;
}

static int next_picture(Movie *m)
{
	int ret;
	while ((ret = avcodec_receive_frame(m->decoder, m->picture)) == AVERROR(EAGAIN))
	{
		ret = av_read_frame(m->format, m->packet);
		if (ret == AVERROR_EOF)
			ret = avcodec_send_packet(m->decoder, NULL);
		else if (ret >= 0 && m->packet->stream_index == m->stream->index)
			ret = avcodec_send_packet(m->decoder, m->packet);
		av_packet_unref(m->packet);
		if (ret < 0 && ret != AVERROR_INVALIDDATA)
			return ret;
	}
	return ret;
}

static int seek_movie(Movie *m, int64_t position)
{
	if (m->out->duration_ms > 0)
		position = FFMIN(position, FFMAX(0, m->out->duration_ms - m->step));
	int64_t stamp = av_rescale_q(position, milliseconds, m->stream->time_base);
	if (m->start != AV_NOPTS_VALUE)
		stamp = av_sat_add64(stamp, m->start);
	if (av_seek_frame(m->format, m->stream->index, stamp, AVSEEK_FLAG_BACKWARD) < 0)
		return 0;
	avcodec_flush_buffers(m->decoder);
	m->target = position;
	m->previous = position - m->step;
	m->displayed = 0;
	return 1;
}

/* Variable frame rate uses the file's presentation times. Raw streams and
   repeated timestamps fall back to the nominal frame interval. */
static int64_t position_ms(Movie *m)
{
	int64_t stamp = m->picture->best_effort_timestamp;
	int64_t value = m->previous + m->step;
	if (stamp != AV_NOPTS_VALUE)
	{
		if (m->start == AV_NOPTS_VALUE)
			m->start = stamp;
		int64_t ms = av_rescale_q(av_sat_sub64(stamp, m->start), m->stream->time_base, milliseconds);
		if ((!m->displayed || ms > m->previous) && ms >= 0 && ms < INT64_MAX / 2)
			value = ms;
	}
	return m->previous = value;
}

static int ready(Movie *m, int64_t position)
{
	if (position + m->step / 2 < m->target)
		return 0;
	int64_t now = av_gettime_relative() / 1000;
	if (!m->displayed)
		m->clock = now - position;
	else if (position - m->out->position_ms < 80)
		return 0; /* at most 12.5 preview frames per second */
	int64_t delay = m->clock + position - now;
	if (delay > 2000 || delay < -1000)
		m->clock = now - position;
	else if (delay < -80)
		return 0;
	while ((delay = m->clock + position - av_gettime_relative() / 1000) > 0)
	{
		if (atomic_load(&m->wire->seek_ms) >= 0)
			return 0;
		av_usleep(FFMIN(delay, 10) * 1000);
	}
	return 1;
}

static void copy_picture(Movie *m, int width, int height)
{
	uint32_t *dst = (uint32_t *)preview_slot(m->wire, m->wire->writer);
	const uint32_t *src = (const uint32_t *)m->argb;
	m->out->width = m->turn % 2 ? height : width;
	m->out->height = m->turn % 2 ? width : height;
	if (!m->turn)
	{
		memcpy(dst, src, (size_t)width * height * 4);
		return;
	}
	for (int y = 0; y < height; y++)
		for (int x = 0; x < width; x++, src++)
		{
			if (m->turn == 1)
				dst[x * height + height - 1 - y] = *src;
			else if (m->turn == 2)
				dst[(height - 1 - y) * width + width - 1 - x] = *src;
			else
				dst[(width - 1 - x) * height + y] = *src;
		}
}

static int convert(Movie *m)
{
	AVFrame *f = m->picture;
	int maxw = m->turn % 2 ? m->wire->height : m->wire->width;
	int maxh = m->turn % 2 ? m->wire->width : m->wire->height;
	double sar = av_q2d(av_guess_sample_aspect_ratio(m->format, m->stream, f));
	if (!(sar > 0 && isfinite(sar)))
		sar = 1;
	double ratio = f->width * sar / f->height;
	int width = FFMAX(1, (int)lround(FFMIN(maxw, maxh * ratio)));
	int height = FFMAX(1, (int)lround(FFMIN(maxh, maxw / ratio)));
	m->scale = sws_getCachedContext(
		m->scale, f->width, f->height, f->format, width, height, AV_PIX_FMT_ARGB, SWS_BILINEAR, NULL, NULL, NULL);
	uint8_t *data[4] = {m->argb};
	int stride[4] = {width * 4};
	if (!m->scale ||
		sws_scale(m->scale, (const uint8_t *const *)f->data, f->linesize, 0, f->height, data, stride) != height)
		return 0;
	copy_picture(m, width, height);
	return 1;
}

static int loop_movie(Movie *m)
{
	if (!m->displayed)
		return 0;
	/* Even a movie shorter than a preview frame has a bounded loop rate. */
	int64_t last = FFMAX(m->out->position_ms + 80, m->previous + m->step);
	ready(m, last);
	return seek_movie(m, 0);
}

/* A truncated file or an unseekable stream can still supply a poster.
   The last delivered image is in a slot borrowed by the lister, so copy
   the last conversion to the next free slot before marking it complete. */
static int last_picture(Movie *m)
{
	if (!m->displayed)
		return 0;
	int width = m->out->width, height = m->out->height;
	if (m->turn % 2)
		copy_picture(m, height, width);
	else
		copy_picture(m, width, height);
	m->out->playing = 0;
	return 1;
}

static int play_movie(Movie *m)
{
	m->previous = -m->step;
	if (m->wire->start_ms > 0)
		seek_movie(m, m->wire->start_ms);
	for (;;)
	{
		int64_t request = atomic_exchange(&m->wire->seek_ms, -1);
		if (request >= 0)
			seek_movie(m, request);
		int ret = next_picture(m);
		if (ret == AVERROR_EOF && m->wire->play && loop_movie(m))
			continue;
		if (ret < 0)
			return last_picture(m);
		int64_t position = position_ms(m);
		if (!ready(m, position))
			continue;
		if (!convert(m))
			return 0;
		m->out->position_ms = position;
		if (!m->wire->play)
			return 1;
		m->out->playing = m->displayed = 1;
		preview_publish(m->wire, m->out);
		alarm(15);
	}
}

int preview_media(PreviewWire *wire, PreviewFrame *frame, int fd)
{
	Movie movie = {.wire = wire, .out = frame};
	av_log_set_level(AV_LOG_QUIET);
	int ret = 0;
	if (input_open(&movie, &fd) && open_video(&movie))
		ret = play_movie(&movie);
	av_free(movie.argb);
	sws_freeContext(movie.scale);
	av_packet_free(&movie.packet);
	av_frame_free(&movie.picture);
	avcodec_free_context(&movie.decoder);
	avformat_close_input(&movie.format);
	if (movie.io)
		av_freep(&movie.io->buffer);
	avio_context_free(&movie.io);
	return ret;
}
