// FFmpeg calls for src/media and src/export. FFmpeg's structs change layout between versions, so
// the code that reads their fields is compiled here against the installed headers. Blood holds
// these objects as opaque handles and keeps the logic: seeking, caching, timing and mixing.
#define _DEFAULT_SOURCE // mkstemp
#include <errno.h>
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavformat/avformat.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/channel_layout.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void set_err(char *err, size_t n, const char *what, const char *path, int rc) {
    char detail[AV_ERROR_MAX_STRING_SIZE] = "";
    if (rc < 0) av_strerror(rc, detail, sizeof detail);
    snprintf(err, n, "%s%s%s%s", what, path, rc < 0 ? ": " : "", detail);
}

// Whether a path stands for numbered images, such as frames/%04d.png.
static int is_sequence(const char *path) { return av_filename_number_test(path) && avio_check(path, 0) < 0; }

// `fps` is for numbered images, which have none of their own.
static AVFormatContext *open_input(const char *path, double fps, char *err, size_t n) {
    AVFormatContext *f = NULL;
    AVDictionary *options = NULL;
    const AVInputFormat *format = NULL;
    av_log_set_level(AV_LOG_ERROR);
    if (is_sequence(path)) {
        char rate[32];
        snprintf(rate, sizeof rate, "%.6f", fps > 0 ? fps : 30);
        format = av_find_input_format("image2");
        av_dict_set(&options, "framerate", rate, 0);
        av_dict_set(&options, "start_number_range", "1000000", 0);
    }
    int rc = avformat_open_input(&f, path, format, &options);
    av_dict_free(&options);
    if (rc < 0) {
        set_err(err, n, "cannot open ", path, rc);
        return NULL;
    }
    if ((rc = avformat_find_stream_info(f, NULL)) < 0) {
        set_err(err, n, "cannot read streams of ", path, rc);
        avformat_close_input(&f);
        return NULL;
    }
    return f;
}

// Frames of an animated picture may last for any time, so it gets the rate that its shortest one needs.
static int is_animation(const AVStream *st) {
    enum AVCodecID id = st->codecpar->codec_id;
    const char *name = avcodec_get_name(id);
    return id == AV_CODEC_ID_GIF || id == AV_CODEC_ID_APNG || !strcmp(name, "webp_anim");
}

static AVRational frame_rate(const AVStream *st) {
    if (is_animation(st) && av_cmp_q(st->r_frame_rate, st->avg_frame_rate) > 0 && av_q2d(st->r_frame_rate) <= 100) return st->r_frame_rate;
    return st->avg_frame_rate.num ? st->avg_frame_rate : st->r_frame_rate;
}

// Counts the frames of a file that does not say how long it is, and finds the seconds to the end of the
// last one. Reads it to the end. Frames without timestamps follow each other, and tell the real frame rate.
static int measure(AVFormatContext *f, int stream, double *duration, double *fps) {
    AVPacket *pkt = av_packet_alloc();
    AVStream *st = f->streams[stream];
    int64_t end = 0, sum = 0, start = st->start_time != AV_NOPTS_VALUE ? st->start_time : 0;
    int count = 0, timed = 0;
    AVRational r = frame_rate(st);
    int64_t frame = r.num > 0 && r.den > 0 ? av_rescale_q(1, av_inv_q(r), st->time_base) : 0;
    while (pkt && av_read_frame(f, pkt) >= 0) {
        if (pkt->stream_index == stream) {
            int64_t length = pkt->duration > 0 ? pkt->duration : frame;
            ++count;
            sum += length;
            if (pkt->pts != AV_NOPTS_VALUE) timed = 1, end = FFMAX(end, pkt->pts - start + length);
        }
        av_packet_unref(pkt);
    }
    av_packet_free(&pkt);
    *duration = (timed ? end : sum) * av_q2d(st->time_base);
    if (!timed && sum > 0) *fps = count / *duration;
    return count;
}

static int is_still(const AVFormatContext *f, const AVStream *st) {
    const char *name = f->iformat->name;
    if (is_sequence(f->url)) return 0;
    size_t len = strlen(name);
    if (strstr(name, "image2") || (len >= 5 && !strcmp(name + len - 5, "_pipe"))) return 1;
    switch (st->codecpar->codec_id) {
        case AV_CODEC_ID_PNG:
        case AV_CODEC_ID_MJPEG:
        case AV_CODEC_ID_BMP:
        case AV_CODEC_ID_TIFF:
        case AV_CODEC_ID_WEBP: return st->nb_frames <= 1;
        case AV_CODEC_ID_GIF: return st->nb_frames == 1;
        default: return 0;
    }
}

// out: has video, has audio, still image, width, height, fps, sample rate, channels, duration.
int32_t mf_av_probe(const char *path, double fps, double *out, char *err, size_t n) {
    AVFormatContext *f = open_input(path, fps, err, n);
    if (!f) return 0;
    int v = av_find_best_stream(f, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    int a = av_find_best_stream(f, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    // Embedded cover art is not a video stream for editing.
    if (v >= 0 && (f->streams[v]->disposition & AV_DISPOSITION_ATTACHED_PIC)) v = -1;
    double duration = f->duration > 0 ? (double)f->duration / AV_TIME_BASE : 0;
    for (int i = 0; i < 9; ++i) out[i] = 0;
    out[0] = v >= 0;
    out[1] = a >= 0;
    if (v >= 0) {
        AVStream *st = f->streams[v];
        AVRational r = frame_rate(st);
        out[3] = st->codecpar->width;
        out[4] = st->codecpar->height;
        out[5] = r.num && r.den ? av_q2d(r) : 30;
        if (is_still(f, st)) out[2] = 1, out[1] = 0, duration = 0;
        else if (duration <= 0 && st->duration > 0) duration = st->duration * av_q2d(st->time_base);
        // A lone frame without a length is a picture, such as an AVIF.
        else if (duration <= 0 && measure(f, v, &duration, &out[5]) == 1 && a < 0) out[2] = 1, duration = 0;
    }
    if (a >= 0 && out[1]) {
        AVStream *st = f->streams[a];
        out[6] = st->codecpar->sample_rate;
        out[7] = st->codecpar->ch_layout.nb_channels;
        if (duration <= 0 && st->duration > 0) duration = st->duration * av_q2d(st->time_base);
    }
    out[8] = duration;
    avformat_close_input(&f);
    return 1;
}

// ---- Listing ----

typedef struct {
    double *at; // the start and the length of each frame, in seconds; a length is 0 when unknown
    size_t count, room;
} FrameList;

void mf_list_close(FrameList *l) {
    if (!l) return;
    av_free(l->at);
    av_free(l);
}

// The frames of a file's video in the order in which the file stores them, without decoding any.
// out: the rate that the file gives, the start of the video, the start of the sound (NAN when it says none), the
// length of the sound, whether the frames have timestamps, seconds per timestamp unit.
// names: the container, the video's codec and the sound's, one on each line.
FrameList *mf_list_open(const char *path, double fps, double *out, char *names, size_t names_size, char *err, size_t n) {
    AVFormatContext *f = open_input(path, fps, err, n);
    if (!f) return NULL;
    FrameList *l = av_mallocz(sizeof *l);
    AVPacket *pkt = av_packet_alloc();
    int v = av_find_best_stream(f, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    int a = av_find_best_stream(f, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (v < 0) {
        snprintf(err, n, "%s has no video stream", path);
        goto fail;
    }
    AVStream *st = f->streams[v];
    double base = av_q2d(st->time_base);
    AVRational r = frame_rate(st);
    double usual = r.num && r.den ? 1.0 / av_q2d(r) : 1.0 / 30;
    int timed = st->start_time != AV_NOPTS_VALUE;
    out[0] = 1.0 / usual;
    out[1] = timed ? st->start_time * base : 0;
    out[2] = NAN;
    out[3] = 0;
    out[4] = timed;
    out[5] = base;
    if (a >= 0) {
        AVStream *sound = f->streams[a];
        if (sound->start_time != AV_NOPTS_VALUE) out[2] = sound->start_time * av_q2d(sound->time_base);
        if (sound->duration > 0) out[3] = sound->duration * av_q2d(sound->time_base);
    }
    snprintf(names, names_size, "%s\n%s\n%s", f->iformat->name, avcodec_get_name(st->codecpar->codec_id), a >= 0 ? avcodec_get_name(f->streams[a]->codecpar->codec_id) : "");
    double next = 0, heard = 0;
    while (av_read_frame(f, pkt) >= 0) {
        // Those marked are cut off by the file itself, and only there to decode others.
        if (pkt->stream_index == v && !(pkt->flags & AV_PKT_FLAG_DISCARD)) {
            if (l->count == l->room) {
                size_t room = l->room ? l->room * 2 : 1024;
                double *more = av_realloc_array(l->at, room * 2, sizeof(double));
                if (!more) {
                    snprintf(err, n, "%s has too many frames", path);
                    goto fail;
                }
                l->at = more;
                l->room = room;
            }
            double at = timed && pkt->pts != AV_NOPTS_VALUE ? pkt->pts * base - out[1] : next;
            double length = pkt->duration > 0 ? pkt->duration * base : 0;
            next = at + (length > 0 ? length : usual);
            l->at[l->count * 2] = at;
            l->at[l->count * 2 + 1] = length;
            ++l->count;
        }
        if (pkt->stream_index == a && pkt->pts != AV_NOPTS_VALUE) heard = FFMAX(heard, (pkt->pts + pkt->duration) * av_q2d(f->streams[a]->time_base));
        av_packet_unref(pkt);
    }
    // WebM does not say how long its sound is.
    if (out[3] == 0 && heard > 0) out[3] = FFMAX(0, heard - (isnan(out[2]) ? 0 : out[2]));
    av_packet_free(&pkt);
    avformat_close_input(&f);
    return l;
fail:
    av_packet_free(&pkt);
    avformat_close_input(&f);
    mf_list_close(l);
    return NULL;
}

int64_t mf_list_count(FrameList *l) { return (int64_t)l->count; }

void mf_list_take(FrameList *l, double *out, size_t size) {
    size_t have = l->count * 2;
    if (have) memcpy(out, l->at, (size < have ? size : have) * sizeof(double));
}

// ---- Video decoding ----

typedef struct {
    AVFormatContext *fmt;
    AVCodecContext *codec;
    AVPacket *pkt;
    AVFrame *cur, *next, *out;
    struct SwsContext *sws;
    int stream;
    double fps;
    int untimed;  // the file has no timestamps
    int skip;     // packets up to the next keyframe
    int64_t from; // frames before this timestamp
} VideoDec;

void mf_vdec_close(VideoDec *d) {
    if (!d) return;
    sws_freeContext(d->sws);
    av_frame_free(&d->cur);
    av_frame_free(&d->next);
    av_frame_free(&d->out);
    av_packet_free(&d->pkt);
    avcodec_free_context(&d->codec);
    if (d->fmt) avformat_close_input(&d->fmt);
    av_free(d);
}

// `threads` is 0 for one on each core, which take longer to give the first frame.
// out: seconds per timestamp unit, start time, frame duration, width, height.
VideoDec *mf_vdec_open(const char *path, double fps, int32_t threads, double *out, char *err, size_t n) {
    VideoDec *d = av_mallocz(sizeof *d);
    if (!(d->fmt = open_input(path, fps, err, n))) goto fail;
    d->fps = fps;
    d->from = AV_NOPTS_VALUE;
    d->stream = av_find_best_stream(d->fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    if (d->stream < 0) {
        snprintf(err, n, "%s has no video stream", path);
        goto fail;
    }
    AVStream *st = d->fmt->streams[d->stream];
    const AVCodec *dec = NULL;
    // Only libvpx reads the alpha of VP8 and VP9.
    const AVDictionaryEntry *alpha = av_dict_get(st->metadata, "alpha_mode", NULL, 0);
    if (alpha && !strcmp(alpha->value, "1")) {
        if (st->codecpar->codec_id == AV_CODEC_ID_VP9) dec = avcodec_find_decoder_by_name("libvpx-vp9");
        if (st->codecpar->codec_id == AV_CODEC_ID_VP8) dec = avcodec_find_decoder_by_name("libvpx");
    }
    if (!dec) dec = avcodec_find_decoder(st->codecpar->codec_id);
    if (!dec) {
        set_err(err, n, "no decoder for video in ", path, 0);
        goto fail;
    }
    d->codec = avcodec_alloc_context3(dec);
    avcodec_parameters_to_context(d->codec, st->codecpar);
    d->codec->thread_count = threads;
    d->codec->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
    if (avcodec_open2(d->codec, dec, NULL) < 0) {
        set_err(err, n, "cannot open video decoder for ", path, 0);
        goto fail;
    }
    double base = av_q2d(st->time_base);
    AVRational r = frame_rate(st);
    out[0] = base;
    // FFmpeg makes some up from the order in the file, which can be a frame late.
    d->untimed = st->start_time == AV_NOPTS_VALUE;
    out[1] = d->untimed ? 0 : st->start_time * base;
    out[2] = r.num && r.den ? 1.0 / av_q2d(r) : 1.0 / 30;
    out[3] = d->codec->width;
    out[4] = d->codec->height;
    d->pkt = av_packet_alloc();
    d->cur = av_frame_alloc();
    d->next = av_frame_alloc();
    d->out = av_frame_alloc();
    return d;
fail:
    mf_vdec_close(d);
    return NULL;
}

// Decodes one frame into `next`, past any that are damaged: 1 for a frame, 0 at the end. out: its
// timestamp (NaN when it has none) and duration, in timestamp units.
int32_t mf_vdec_decode(VideoDec *d, double *out) {
    // After the last packet, damaged frames can still come out, but not without end.
    for (int late = 0; late < 1000;) {
        int rc = avcodec_receive_frame(d->codec, d->next);
        if (rc == 0) {
            // Those that come after the keyframe but show before it need frames that were not read.
            if (d->from != AV_NOPTS_VALUE && d->next->best_effort_timestamp < d->from) continue;
            out[0] = d->untimed || d->next->best_effort_timestamp == AV_NOPTS_VALUE ? NAN : (double)d->next->best_effort_timestamp;
            out[1] = (double)d->next->duration;
            return 1;
        }
        if (rc == AVERROR_EOF) return 0;
        if (av_read_frame(d->fmt, d->pkt) < 0) {
            avcodec_send_packet(d->codec, NULL);
            ++late;
            continue;
        }
        if (d->pkt->stream_index == d->stream) {
            if (d->skip && d->pkt->flags & AV_PKT_FLAG_KEY) d->skip = 0, d->from = d->pkt->pts;
            if (!d->skip) avcodec_send_packet(d->codec, d->pkt);
        }
        av_packet_unref(d->pkt);
    }
    return 0;
}

// Makes the frame just decoded the current one.
void mf_vdec_take(VideoDec *d) {
    av_frame_unref(d->cur);
    av_frame_move_ref(d->cur, d->next);
}

// Goes back to the first frame or, for a time after it, to one near `ts`: a file without an index can
// have its next keyframe after that. Returns whether it is the first.
int32_t mf_vdec_seek(VideoDec *d, int64_t ts) {
    AVStream *st = d->fmt->streams[d->stream];
    // FFmpeg cannot seek in animated WebP, and finds nothing more in a JPEG or TGA it has read once, so
    // start again there. A stream without timestamps has no other place that is known.
    int first = ts == INT64_MIN || !strcmp(d->fmt->iformat->name, "webp_anim") || is_still(d->fmt, st) || d->untimed ||
                av_seek_frame(d->fmt, d->stream, ts, AVSEEK_FLAG_BACKWARD) < 0;
    if (first) {
        char err[64];
        AVFormatContext *again = open_input(d->fmt->url, d->fps, err, sizeof err);
        if (again) {
            avformat_close_input(&d->fmt);
            d->fmt = again;
        }
    }
    avcodec_flush_buffers(d->codec);
    av_frame_unref(d->cur);
    av_frame_unref(d->next);
    d->skip = !first;
    d->from = AV_NOPTS_VALUE;
    return first;
}

// Timestamp of the last known keyframe at or before ts; NaN when the index has none.
double mf_vdec_keyframe(VideoDec *d, int64_t ts) {
    AVStream *st = d->fmt->streams[d->stream];
    int i = av_index_search_timestamp(st, ts, AVSEEK_FLAG_BACKWARD);
    const AVIndexEntry *e = i >= 0 ? avformat_index_get_entry(st, i) : NULL;
    return e ? (double)e->timestamp : NAN;
}

// Converts the current frame to w x h full-range RGBA with premultiplied alpha.
int32_t mf_vdec_convert(VideoDec *d, uint8_t *dst, size_t size, int32_t w, int32_t h) {
    if (size < (size_t)w * h * 4) return 0;
    if (!d->sws) {
        // A dynamic context reads sizes and colors from the frames and uses several threads.
        if (!(d->sws = sws_alloc_context())) return 0;
        d->sws->flags = SWS_BILINEAR;
        d->sws->threads = 0;
    }
    AVFrame *src = d->cur, *out = d->out;
    if (!src || !out) return 0;
    av_frame_unref(out);
    const AVPixFmtDescriptor *fd = av_pix_fmt_desc_get(src->format);
    if (!fd || !(fd->flags & AV_PIX_FMT_FLAG_RGB)) {
        // Honor the frame's matrix and range; untagged HD is almost always BT.709.
        switch (src->colorspace) {
            case AVCOL_SPC_BT709: break;
            case AVCOL_SPC_BT2020_NCL:
            case AVCOL_SPC_BT2020_CL: src->colorspace = AVCOL_SPC_BT2020_NCL; break;
            case AVCOL_SPC_SMPTE170M:
            case AVCOL_SPC_BT470BG: src->colorspace = AVCOL_SPC_SMPTE170M; break;
            default: src->colorspace = src->height >= 720 ? AVCOL_SPC_BT709 : AVCOL_SPC_SMPTE170M;
        }
        if (src->color_range != AVCOL_RANGE_JPEG) src->color_range = AVCOL_RANGE_MPEG;
    }
    out->format = AV_PIX_FMT_RGBA;
    out->width = w;
    out->height = h;
    out->color_range = AVCOL_RANGE_JPEG;
    out->colorspace = AVCOL_SPC_RGB;
    out->color_primaries = src->color_primaries;
    out->color_trc = src->color_trc;
    out->data[0] = dst;
    out->linesize[0] = w * 4;
    int rc = sws_scale_frame(d->sws, out, src);
    if (rc >= 0 && fd && (fd->flags & AV_PIX_FMT_FLAG_ALPHA)) {
        for (size_t i = 0; i < (size_t)w * h * 4; i += 4) {
            uint32_t a = dst[i + 3];
            for (int c = 0; c < 3; ++c) {
                uint32_t t = dst[i + c] * a + 128;
                dst[i + c] = (uint8_t)((t + (t >> 8)) >> 8);
            }
        }
    }
    return rc >= 0;
}

// ---- Audio decoding ----

typedef struct {
    AVFormatContext *fmt;
    AVCodecContext *codec;
    SwrContext *swr;
    AVPacket *pkt;
    AVFrame *frame;
    int stream, flushing, done;
} AudioDec;

void mf_adec_close(AudioDec *d) {
    if (!d) return;
    av_frame_free(&d->frame);
    av_packet_free(&d->pkt);
    swr_free(&d->swr);
    avcodec_free_context(&d->codec);
    if (d->fmt) avformat_close_input(&d->fmt);
    av_free(d);
}

AudioDec *mf_adec_open(const char *path, int32_t rate, char *err, size_t n) {
    AudioDec *d = av_mallocz(sizeof *d);
    if (!(d->fmt = open_input(path, 0, err, n))) goto fail;
    d->stream = av_find_best_stream(d->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (d->stream < 0) {
        snprintf(err, n, "%s has no audio stream", path);
        goto fail;
    }
    AVStream *st = d->fmt->streams[d->stream];
    const AVCodec *dec = avcodec_find_decoder(st->codecpar->codec_id);
    if (!dec) {
        set_err(err, n, "no decoder for audio in ", path, 0);
        goto fail;
    }
    d->codec = avcodec_alloc_context3(dec);
    avcodec_parameters_to_context(d->codec, st->codecpar);
    if (avcodec_open2(d->codec, dec, NULL) < 0) {
        set_err(err, n, "cannot open audio decoder for ", path, 0);
        goto fail;
    }
    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO, in = {0};
    if (d->codec->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) av_channel_layout_default(&in, d->codec->ch_layout.nb_channels);
    else av_channel_layout_copy(&in, &d->codec->ch_layout);
    swr_alloc_set_opts2(&d->swr, &stereo, AV_SAMPLE_FMT_FLT, rate, &in, d->codec->sample_fmt, d->codec->sample_rate, 0, NULL);
    // Mono plays at unity on both channels, not at the -3 dB default.
    if (d->swr && d->codec->ch_layout.nb_channels == 1) {
        const double unity[2] = {1.0, 1.0};
        swr_set_matrix(d->swr, unity, 1);
    }
    av_channel_layout_uninit(&in);
    if (!d->swr || swr_init(d->swr) < 0) {
        set_err(err, n, "cannot set up resampler for ", path, 0);
        goto fail;
    }
    d->pkt = av_packet_alloc();
    d->frame = av_frame_alloc();
    return d;
fail:
    mf_adec_close(d);
    return NULL;
}

// Decodes the next frame and returns the most stereo frames it can resample to; 0 at the end.
int32_t mf_adec_next(AudioDec *d) {
    while (!d->done) {
        av_frame_unref(d->frame);
        int rc = avcodec_receive_frame(d->codec, d->frame);
        if (rc == 0) {
            int out = swr_get_out_samples(d->swr, d->frame->nb_samples);
            if (out > 0) return out;
            continue;
        }
        if (d->flushing) {
            d->done = 1;
            int out = swr_get_out_samples(d->swr, 0);
            return out > 0 ? out : 0;
        }
        rc = av_read_frame(d->fmt, d->pkt);
        if (rc < 0) {
            d->flushing = 1;
            avcodec_send_packet(d->codec, NULL);
            continue;
        }
        if (d->pkt->stream_index == d->stream) avcodec_send_packet(d->codec, d->pkt);
        av_packet_unref(d->pkt);
    }
    return 0;
}

// Writes the frame from mf_adec_next as interleaved stereo. Returns the frames written.
int32_t mf_adec_take(AudioDec *d, float *dst, size_t samples) {
    uint8_t *out = (uint8_t *)dst;
    int got = d->done ? swr_convert(d->swr, &out, (int)(samples / 2), NULL, 0)
                      : swr_convert(d->swr, &out, (int)(samples / 2), (const uint8_t **)d->frame->extended_data, d->frame->nb_samples);
    return got > 0 ? got : 0;
}

// ---- Encoding ----

int32_t mf_straight(const uint8_t *src, size_t size, uint8_t *dst, size_t room, int32_t w, int32_t h);
void mf_whole_alpha(uint8_t *px, size_t size);

// What an encoder gets of a frame's alpha.
enum { OPAQUE, STRAIGHT, PREMULTIPLIED };

typedef struct {
    AVFormatContext *oc;
    AVCodecContext *venc, *aenc;
    AVStream *vst, *ast;
    AVFrame *vframe, *aframe, *rgba;
    AVPacket *pkt;
    struct SwsContext *sws;
    // For an encoder that does not take the project's sample rate.
    SwrContext *swr;
    AVAudioFifo *fifo;
    uint8_t *px; // the frame as the encoder wants its alpha
    int w, h, alpha, opened;
    // What the encoder takes. There is no venc for H.264, whose packets come from src/h264.
    enum AVPixelFormat pixels;
    AVRational rate;
    int64_t audio_pts;
} Encoder;

void mf_enc_close(Encoder *m) {
    if (!m) return;
    sws_freeContext(m->sws);
    swr_free(&m->swr);
    if (m->fifo) av_audio_fifo_free(m->fifo);
    av_free(m->px);
    av_frame_free(&m->rgba);
    av_frame_free(&m->vframe);
    av_frame_free(&m->aframe);
    av_packet_free(&m->pkt);
    avcodec_free_context(&m->venc);
    avcodec_free_context(&m->aenc);
    if (m->oc) {
        if (m->opened) avio_closep(&m->oc->pb);
        avformat_free_context(m->oc);
    }
    av_free(m);
}

// An encoder for a kind of video, with the pixels it gets.
typedef struct {
    const char *codec, *name;
    int alpha;
    enum AVPixelFormat pixels;
} VideoChoice;

// In the order they are tried. "h264" is not among them: src/h264 makes that.
static const VideoChoice video_choices[] = {
    {"h264-hardware", "h264_videotoolbox", OPAQUE, AV_PIX_FMT_YUV420P},
    {"hevc", "hevc_videotoolbox", OPAQUE, AV_PIX_FMT_YUV420P},
    {"hevc", "libx265", OPAQUE, AV_PIX_FMT_YUV420P},
    // VideoToolbox takes HEVC's colors as premultiplied, and says so in the file.
    {"hevc", "hevc_videotoolbox", PREMULTIPLIED, AV_PIX_FMT_AYUV},
    {"prores", "prores_videotoolbox", OPAQUE, AV_PIX_FMT_P210LE},
    {"prores", "prores_ks", OPAQUE, AV_PIX_FMT_YUV422P10LE},
    {"prores4444", "prores_videotoolbox", OPAQUE, AV_PIX_FMT_P416LE},
    {"prores4444", "prores_ks", OPAQUE, AV_PIX_FMT_YUV444P10LE},
    {"prores4444", "prores_videotoolbox", STRAIGHT, AV_PIX_FMT_AYUV64LE},
    {"prores4444", "prores_ks", STRAIGHT, AV_PIX_FMT_YUVA444P10LE},
    {"vp9", "libvpx-vp9", OPAQUE, AV_PIX_FMT_YUV420P},
    {"vp9", "libvpx-vp9", STRAIGHT, AV_PIX_FMT_YUVA420P},
};

// The least level for the size and rate (table A-1). Left to itself, VideoToolbox does not look at the rate.
// 0 lets it choose.
static int h264_level(int w, int h, double fps) {
    static const int levels[][3] = {{31, 3600, 108000}, {40, 8192, 245760}, {42, 8704, 522240}, {51, 36864, 983040}, {52, 36864, 2073600}};
    int blocks = ((w + 15) / 16) * ((h + 15) / 16);
    for (size_t i = 0; i < sizeof levels / sizeof *levels; ++i)
        if (blocks <= levels[i][1] && blocks * fps <= levels[i][2]) return levels[i][0];
    return 0;
}

static int open_video(Encoder *m, const VideoChoice *choice, const AVCodec *vc, int w, int h, AVRational rate, int crf) {
    AVCodecContext *c = m->venc = avcodec_alloc_context3(vc);
    c->width = w;
    c->height = h;
    c->time_base = av_inv_q(rate);
    c->framerate = rate;
    c->pix_fmt = choice->pixels;
    c->gop_size = FFMAX(1, (int)(av_q2d(rate) * 2));
    c->color_range = AVCOL_RANGE_MPEG;
    c->colorspace = AVCOL_SPC_BT709;
    c->color_primaries = AVCOL_PRI_BT709;
    c->color_trc = AVCOL_TRC_BT709;
    if (!strcmp(vc->name, "libx265")) {
        c->max_b_frames = 2;
        av_opt_set(c->priv_data, "preset", "medium", 0);
        av_opt_set_double(c->priv_data, "crf", crf, 0);
        av_opt_set(c->priv_data, "x265-params", "log-level=error", 0);
    } else if (!strcmp(vc->name, "hevc_videotoolbox") || !strcmp(vc->name, "h264_videotoolbox")) {
        // Its B-frames come out with DTS after PTS, which the mp4 muxer rejects. Constant quality
        // 116 - 2 * crf is about what crf means for the others, and for H.264 100 - 2 * crf is as good, and as
        // large, as what src/h264 makes.
        c->max_b_frames = 0;
        c->flags |= AV_CODEC_FLAG_QSCALE;
        c->global_quality = av_clip((c->codec_id == AV_CODEC_ID_H264 ? 100 : 116) - 2 * crf, 1, 100) * FF_QP2LAMBDA;
        if (c->codec_id == AV_CODEC_ID_H264) {
            av_opt_set(c->priv_data, "profile", "high", 0);
            av_opt_set_int(c->priv_data, "level", h264_level(w, h, av_q2d(rate)), 0);
        }
        // As good as the picture gets: edges of text live in the alpha.
        if (choice->alpha) av_opt_set_double(c->priv_data, "alpha_quality", 1, 0);
    } else if (!strcmp(vc->name, "prores_videotoolbox") || !strcmp(vc->name, "prores_ks")) {
        int full = !strcmp(choice->codec, "prores4444");
        av_opt_set(c->priv_data, "profile", full ? "4444" : "hq", 0);
        if (!strcmp(vc->name, "prores_videotoolbox")) av_opt_set_int(c->priv_data, "allow_sw", 1, 0);
        // Players and editors know files by who made them, and some take only Apple's.
        else av_opt_set(c->priv_data, "vendor", "apl0", 0);
        c->gop_size = 1;
        c->max_b_frames = 0;
    } else {
        c->bit_rate = 0;
        av_opt_set_int(c->priv_data, "crf", crf, 0);
        av_opt_set(c->priv_data, "deadline", "good", 0);
        av_opt_set_int(c->priv_data, "cpu-used", 3, 0);
        av_opt_set_int(c->priv_data, "row-mt", 1, 0);
        int tiles = 0;
        while (tiles < 4 && w >> (tiles + 1) >= 256) ++tiles;
        av_opt_set_int(c->priv_data, "tile-columns", tiles, 0);
        // An altered reference frame is hidden, and the alpha next to it would be of another frame.
        if (choice->alpha) av_opt_set_int(c->priv_data, "auto-alt-ref", 0, 0);
        c->gop_size = FFMAX(1, (int)(av_q2d(rate) * 4));
    }
    if (c->codec_id == AV_CODEC_ID_HEVC) c->codec_tag = MKTAG('h', 'v', 'c', '1'); // Apple's players take no other
    if (m->oc->oformat->flags & AVFMT_GLOBALHEADER) c->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    // Software takes over where H.264's hardware will not start, so that is nothing to print.
    if (c->codec_id == AV_CODEC_ID_H264) av_log_set_level(AV_LOG_QUIET);
    int opened = avcodec_open2(c, vc, NULL) >= 0;
    av_log_set_level(AV_LOG_ERROR);
    if (opened) return 1;
    avcodec_free_context(&m->venc);
    return 0;
}

static int supports(const enum AVSampleFormat *f, int count, enum AVSampleFormat want) {
    if (!f) return 1;
    for (int i = 0; i < count; ++i)
        if (f[i] == want) return 1;
    return 0;
}

static int open_audio(Encoder *m, const AVCodec *ac, int rate, int bitrate) {
    AVCodecContext *c = m->aenc = avcodec_alloc_context3(ac);
    const void *found = NULL;
    int count = 0;
    avcodec_get_supported_config(c, ac, AV_CODEC_CONFIG_SAMPLE_FORMAT, 0, &found, &count);
    const enum AVSampleFormat formats[] = {AV_SAMPLE_FMT_FLTP, AV_SAMPLE_FMT_FLT, AV_SAMPLE_FMT_S32, AV_SAMPLE_FMT_S16};
    int f = 0;
    while (f < 3 && !supports(found, count, formats[f])) ++f;
    c->sample_fmt = formats[f];
    // Opus has a few rates of its own.
    c->sample_rate = ac->id == AV_CODEC_ID_OPUS ? 48000 : rate;
    c->ch_layout = (AVChannelLayout)AV_CHANNEL_LAYOUT_STEREO;
    if (ac->id != AV_CODEC_ID_PCM_S24LE) c->bit_rate = bitrate;
    c->time_base = (AVRational){1, c->sample_rate};
    // FFmpeg's own Opus encoder calls itself experimental.
    if (ac->capabilities & AV_CODEC_CAP_EXPERIMENTAL) c->strict_std_compliance = FF_COMPLIANCE_EXPERIMENTAL;
    if (m->oc->oformat->flags & AVFMT_GLOBALHEADER) c->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    if (supports(found, count, c->sample_fmt) && avcodec_open2(c, ac, NULL) >= 0) {
        if (c->sample_rate == rate) return 1;
        swr_alloc_set_opts2(&m->swr, &c->ch_layout, c->sample_fmt, c->sample_rate, &c->ch_layout, AV_SAMPLE_FMT_FLT, rate, 0, NULL);
        m->fifo = av_audio_fifo_alloc(c->sample_fmt, 2, 1);
        if (m->swr && m->fifo && swr_init(m->swr) >= 0) return 1;
        swr_free(&m->swr);
        if (m->fifo) av_audio_fifo_free(m->fifo), m->fifo = NULL;
    }
    avcodec_free_context(&m->aenc);
    return 0;
}

// Says why no encoder opened: which ones this FFmpeg lacks, and which would not start.
static void no_encoder(char *err, size_t n, const char *what, const char *missing, const char *refused) {
    if (*refused) snprintf(err, n, "cannot start an encoder for %s at this size: %s refused", what, refused);
    else snprintf(err, n, "cannot write %s: this FFmpeg was built without %s; install one that has it", what, missing);
}

static void add_name(char *list, size_t n, const char *name) {
    size_t at = strlen(list);
    snprintf(list + at, n - at, "%s%s", at ? " and " : "", name);
}

// Describes a stream of H.264 that comes from outside.
static void open_h264(Encoder *m, const uint8_t *head, size_t size) {
    AVCodecParameters *p = m->vst->codecpar;
    p->codec_type = AVMEDIA_TYPE_VIDEO;
    p->codec_id = AV_CODEC_ID_H264;
    p->width = m->w;
    p->height = m->h;
    p->format = AV_PIX_FMT_YUV420P;
    p->framerate = m->rate;
    p->profile = AV_PROFILE_H264_HIGH;
    p->level = head[3];
    p->video_delay = 1;
    p->color_range = AVCOL_RANGE_MPEG;
    p->color_space = AVCOL_SPC_BT709;
    p->color_primaries = AVCOL_PRI_BT709;
    p->color_trc = AVCOL_TRC_BT709;
    p->chroma_location = AVCHROMA_LOC_LEFT;
    p->extradata = av_mallocz(size + AV_INPUT_BUFFER_PADDING_SIZE);
    if (!p->extradata) return;
    memcpy(p->extradata, head, size);
    p->extradata_size = (int)size;
}

// `head` is what a file says of H.264 before its first frame (avcC), and empty for others.
// `muxer` is mp4, mov or webm, and `codec` h264, h264-hardware, hevc, prores, prores4444 or vp9.
Encoder *mf_enc_open(const char *path, const char *muxer, const char *codec, int32_t alpha, int32_t w, int32_t h, double fps, int32_t rate, int32_t crf, int32_t bitrate, const uint8_t *head, size_t head_size, char *err, size_t n) {
    Encoder *m = av_mallocz(sizeof *m);
    char missing[128] = "", refused[128] = "";
    int own = !strcmp(codec, "h264");
    m->w = w;
    m->h = h;
    m->pixels = AV_PIX_FMT_YUV420P;
    av_log_set_level(AV_LOG_ERROR);
    int rc = avformat_alloc_output_context2(&m->oc, NULL, muxer, path);
    if (rc < 0 || !m->oc) {
        snprintf(err, n, "cannot write .%s: this FFmpeg was built without the %s muxer; install one that has it", muxer, muxer);
        goto fail;
    }
    m->pkt = av_packet_alloc();
    AVRational r = m->rate = av_d2q(fps, 100000); // as in mf_enc_rate
    for (size_t i = 0; !own && i < sizeof video_choices / sizeof *video_choices && !m->venc; ++i) {
        const VideoChoice *choice = &video_choices[i];
        if (strcmp(choice->codec, codec) || !choice->alpha != !alpha) continue;
        const AVCodec *vc = avcodec_find_encoder_by_name(choice->name);
        if (vc && open_video(m, choice, vc, w, h, r, crf)) m->alpha = choice->alpha, m->pixels = choice->pixels;
        else if (vc) add_name(refused, sizeof refused, vc->name);
        else add_name(missing, sizeof missing, choice->name);
    }
    if (!own && !m->venc) {
        const char *what = !strcmp(codec, "vp9") ? "VP9" : !strcmp(codec, "h264-hardware") ? "H.264 with encoder=hardware" : strcmp(codec, "hevc") ? "ProRes" : alpha ? "HEVC with alpha" : "HEVC";
        no_encoder(err, n, what, missing, refused);
        goto fail;
    }
    m->vst = avformat_new_stream(m->oc, NULL);
    if (own) open_h264(m, head, head_size);
    else avcodec_parameters_from_context(m->vst->codecpar, m->venc);
    m->vst->time_base = av_inv_q(r);
    m->vst->avg_frame_rate = r;
    const char *aac[] = {"aac_at", "aac"}, *opus[] = {"libopus", "opus"}, *pcm[] = {"pcm_s24le", "pcm_s24le"};
    int webm = !strcmp(muxer, "webm"), uncompressed = !strncmp(codec, "prores", 6);
    const char **audio = webm ? opus : uncompressed ? pcm : aac;
    missing[0] = refused[0] = 0;
    for (int i = 0; i < 2 && !m->aenc; ++i) {
        const AVCodec *ac = avcodec_find_encoder_by_name(audio[i]);
        if (ac && !open_audio(m, ac, rate, bitrate)) add_name(refused, sizeof refused, audio[i]);
        else if (!ac) add_name(missing, sizeof missing, audio[i]);
    }
    if (!m->aenc) {
        no_encoder(err, n, webm ? "Opus sound" : uncompressed ? "PCM sound" : "AAC sound", missing, refused);
        goto fail;
    }
    m->ast = avformat_new_stream(m->oc, NULL);
    avcodec_parameters_from_context(m->ast->codecpar, m->aenc);
    m->ast->time_base = m->aenc->time_base;
    return m;
fail:
    mf_enc_close(m);
    return NULL;
}

// Adds a chapter; times are in milliseconds. Call before mf_enc_begin.
void mf_enc_chapter(Encoder *m, int64_t start, int64_t end, const char *title) {
    AVChapter *ch = av_mallocz(sizeof *ch);
    int count = (int)m->oc->nb_chapters;
    ch->id = count + 1;
    ch->time_base = (AVRational){1, 1000};
    ch->start = start;
    ch->end = end;
    av_dict_set(&ch->metadata, "title", title, 0);
    av_dynarray_add(&m->oc->chapters, &count, ch);
    m->oc->nb_chapters = (unsigned)count;
}

// Writes the header. Returns how many samples a call to mf_enc_audio takes, or 0 on failure.
int32_t mf_enc_begin(Encoder *m, const char *path, char *err, size_t n) {
    int rc = avio_open(&m->oc->pb, path, AVIO_FLAG_WRITE);
    if (rc < 0) {
        set_err(err, n, "cannot write ", path, rc);
        return 0;
    }
    m->opened = 1;
    if ((rc = avformat_write_header(m->oc, NULL)) < 0) {
        set_err(err, n, "cannot write the header of ", path, rc);
        return 0;
    }
    int size = m->aenc->frame_size > 0 ? m->aenc->frame_size : 1024;
    AVFrame *v = m->vframe = av_frame_alloc(), *a = m->aframe = av_frame_alloc(), *s = m->rgba = av_frame_alloc();
    m->sws = sws_alloc_context();
    if (m->alpha) m->px = av_malloc((size_t)m->w * m->h * 4);
    if (!v || !a || !s || !m->sws || (m->alpha && !m->px)) {
        set_err(err, n, "cannot allocate the color converter", "", 0);
        return 0;
    }
    v->format = m->pixels;
    v->width = s->width = m->w;
    v->height = s->height = m->h;
    av_frame_get_buffer(v, 0);
    v->colorspace = AVCOL_SPC_BT709;
    v->color_range = AVCOL_RANGE_MPEG;
    v->color_primaries = s->color_primaries = AVCOL_PRI_BT709;
    v->color_trc = s->color_trc = AVCOL_TRC_BT709;
    s->format = m->alpha ? AV_PIX_FMT_RGBA : AV_PIX_FMT_RGB0;
    s->colorspace = AVCOL_SPC_RGB;
    s->color_range = AVCOL_RANGE_JPEG;
    m->sws->flags = SWS_BICUBIC;
    m->sws->threads = 0;
    a->format = m->aenc->sample_fmt;
    a->sample_rate = m->aenc->sample_rate;
    av_channel_layout_copy(&a->ch_layout, &m->aenc->ch_layout);
    a->nb_samples = size;
    av_frame_get_buffer(a, 0);
    return size;
}

static int send_frame(Encoder *m, AVCodecContext *enc, AVStream *st, AVFrame *frame, char *err, size_t n) {
    int rc = avcodec_send_frame(enc, frame);
    if (rc < 0 && rc != AVERROR_EOF) {
        set_err(err, n, "encode failed", "", rc);
        return 0;
    }
    for (;;) {
        rc = avcodec_receive_packet(enc, m->pkt);
        if (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF) return 1;
        if (rc < 0) {
            set_err(err, n, "encode failed", "", rc);
            return 0;
        }
        av_packet_rescale_ts(m->pkt, enc->time_base, st->time_base);
        m->pkt->stream_index = st->index;
        if ((rc = av_interleaved_write_frame(m->oc, m->pkt)) < 0) {
            set_err(err, n, "cannot write packet", "", rc);
            return 0;
        }
    }
}

// Whether frames can come as the Y, U and V planes that the GPU makes.
int32_t mf_enc_planes(Encoder *m) { return m->pixels == AV_PIX_FMT_YUV420P; }

// Turns premultiplied RGBA into what the encoder takes, in m->vframe.
static int convert(Encoder *m, const uint8_t *px, size_t size, char *err, size_t n) {
    size_t w = (size_t)m->w, h = (size_t)m->h;
    int rc = size < w * h * 4 ? AVERROR(EINVAL) : av_frame_make_writable(m->vframe);
    if (rc >= 0 && m->alpha == STRAIGHT) {
        if (!mf_straight(px, size, m->px, w * h * 4, m->w, m->h)) rc = AVERROR(ENOMEM);
    } else if (rc >= 0 && m->alpha) {
        memcpy(m->px, px, w * h * 4);
        mf_whole_alpha(m->px, w * h * 4);
    }
    m->rgba->data[0] = m->alpha ? m->px : (uint8_t *)px;
    m->rgba->linesize[0] = m->w * 4;
    if (rc >= 0) rc = sws_scale_frame(m->sws, m->vframe, m->rgba);
    if (rc < 0) set_err(err, n, "cannot convert frame colors", "", rc);
    return rc >= 0;
}

static const enum AVPixelFormat planar = AV_PIX_FMT_YUV420P;

// `px` holds the Y, U and V planes one after the other when `planes` is not 0, else premultiplied RGBA.
int32_t mf_enc_video(Encoder *m, const uint8_t *px, size_t size, int32_t planes, int64_t index, char *err, size_t n) {
    if (planes) {
        const uint8_t *from[4];
        int rows[4];
        int need = av_image_fill_arrays((uint8_t **)from, rows, px, planar, m->w, m->h, 1);
        int rc = need < 0 || size < (size_t)need ? AVERROR(EINVAL) : av_frame_make_writable(m->vframe);
        if (rc < 0) {
            set_err(err, n, "cannot take the frame", "", rc);
            return 0;
        }
        av_image_copy(m->vframe->data, m->vframe->linesize, from, rows, planar, m->w, m->h);
    } else if (!convert(m, px, size, err, n)) return 0;
    m->vframe->pts = index;
    return send_frame(m, m->venc, m->vst, m->vframe, err, n);
}

// Frames a second as a fraction, as files have it.
void mf_enc_rate(double fps, uint32_t *out) {
    AVRational r = av_d2q(fps, 100000);
    out[0] = (uint32_t)r.num;
    out[1] = (uint32_t)r.den;
}

// Turns premultiplied RGBA into the Y, U and V planes, one after the other.
int32_t mf_enc_to_planes(Encoder *m, const uint8_t *px, size_t size, uint8_t *out, size_t room, char *err, size_t n) {
    if (!convert(m, px, size, err, n)) return 0;
    int rc = av_image_copy_to_buffer(out, (int)room, (const uint8_t *const *)m->vframe->data, m->vframe->linesize, planar, m->w, m->h, 1);
    if (rc < 0) set_err(err, n, "cannot convert frame colors", "", rc);
    return rc >= 0;
}

// Writes a frame of H.264. `show` and `decode` are its places in the order to show and to decode.
int32_t mf_enc_packet(Encoder *m, const uint8_t *data, size_t size, int64_t show, int64_t decode, int32_t key, char *err, size_t n) {
    int rc = av_new_packet(m->pkt, (int)size);
    if (rc >= 0) {
        memcpy(m->pkt->data, data, size);
        m->pkt->pts = show;
        m->pkt->dts = decode;
        m->pkt->duration = 1;
        if (key) m->pkt->flags |= AV_PKT_FLAG_KEY;
        av_packet_rescale_ts(m->pkt, av_inv_q(m->rate), m->vst->time_base);
        m->pkt->stream_index = m->vst->index;
        rc = av_interleaved_write_frame(m->oc, m->pkt);
    }
    if (rc < 0) set_err(err, n, "cannot write packet", "", rc);
    return rc >= 0;
}

// Sends what the resampler has made in whole frames, and at the end the rest.
static int send_resampled(Encoder *m, int last, char *err, size_t n) {
    int size = m->aenc->frame_size > 0 ? m->aenc->frame_size : 1024;
    while (av_audio_fifo_size(m->fifo) >= (last ? 1 : size)) {
        av_frame_make_writable(m->aframe);
        m->aframe->nb_samples = av_audio_fifo_read(m->fifo, (void **)m->aframe->data, size);
        m->aframe->pts = m->audio_pts;
        m->audio_pts += m->aframe->nb_samples;
        if (!send_frame(m, m->aenc, m->ast, m->aframe, err, n)) return 0;
    }
    return 1;
}

static int resample(Encoder *m, const float *stereo, int frames, char *err, size_t n) {
    int room = swr_get_out_samples(m->swr, frames);
    uint8_t *out[2] = {NULL};
    if (room <= 0) return 1;
    int rc = av_samples_alloc(out, NULL, 2, room, m->aenc->sample_fmt, 0);
    if (rc >= 0) rc = swr_convert(m->swr, out, room, stereo ? (const uint8_t *[]){(const uint8_t *)stereo} : NULL, frames);
    if (rc > 0) rc = av_audio_fifo_write(m->fifo, (void **)out, rc);
    av_freep(&out[0]);
    if (rc >= 0) return 1;
    set_err(err, n, "cannot resample the sound", "", rc);
    return 0;
}

// At most one encoder frame of interleaved stereo.
int32_t mf_enc_audio(Encoder *m, const float *stereo, size_t samples, char *err, size_t n) {
    int frames = (int)(samples / 2);
    if (m->swr) return resample(m, stereo, frames, err, n) && send_resampled(m, 0, err, n);
    av_frame_make_writable(m->aframe);
    m->aframe->nb_samples = frames;
    if (m->aenc->sample_fmt == AV_SAMPLE_FMT_S16) {
        int16_t *out = (int16_t *)m->aframe->data[0];
        for (int i = 0; i < frames * 2; ++i) out[i] = (int16_t)lrintf(av_clipf(stereo[i], -1, 1) * 32767);
    } else if (m->aenc->sample_fmt == AV_SAMPLE_FMT_S32) {
        // 24 bits, in the upper part.
        int32_t *out = (int32_t *)m->aframe->data[0];
        for (int i = 0; i < frames * 2; ++i) out[i] = (int32_t)lrint(av_clipd(stereo[i], -1, 1) * 8388607) * 256;
    } else if (m->aenc->sample_fmt == AV_SAMPLE_FMT_FLT) {
        memcpy(m->aframe->data[0], stereo, (size_t)frames * 2 * sizeof(float));
    } else {
        float *l = (float *)m->aframe->data[0], *r = (float *)m->aframe->data[1];
        for (int i = 0; i < frames; ++i) l[i] = stereo[i * 2], r[i] = stereo[i * 2 + 1];
    }
    m->aframe->pts = m->audio_pts;
    m->audio_pts += frames;
    return send_frame(m, m->aenc, m->ast, m->aframe, err, n);
}

int32_t mf_enc_finish(Encoder *m, char *err, size_t n) {
    if (m->swr && !(resample(m, NULL, 0, err, n) && send_resampled(m, 1, err, n))) return 0;
    if ((m->venc && !send_frame(m, m->venc, m->vst, NULL, err, n)) || !send_frame(m, m->aenc, m->ast, NULL, err, n)) return 0;
    int rc = av_write_trailer(m->oc);
    if (rc < 0) set_err(err, n, "cannot finish the file", "", rc);
    return rc >= 0;
}

// ---- RNNoise through the arnndn filter ----

typedef struct {
    AVFilterGraph *graph;
    AVFilterContext *src, *sink;
    AVFrame *out;
    int rate;
    int64_t pts;
} Denoise;

void mf_dn_close(Denoise *d) {
    if (!d) return;
    avfilter_graph_free(&d->graph);
    av_frame_free(&d->out);
    av_free(d);
}

static int make_filter(Denoise *d, AVFilterContext **ctx, const char *filter, const char *name, const char *args) {
    return avfilter_graph_create_filter(ctx, avfilter_get_by_name(filter), name, args, NULL, d->graph) >= 0;
}

extern const char mf_rnnoise_model[];

// arnndn reads its model from a path, so the built-in one goes through a private file that is gone
// once the filter has read it. False when it cannot be written.
static int write_model(char *path, size_t n) {
    const char *dir = getenv("TMPDIR");
    snprintf(path, n, "%s/meshframe-rnnoise-XXXXXX", dir && *dir ? dir : "/tmp");
    int fd = mkstemp(path);
    if (fd < 0) return 0;
    size_t left = strlen(mf_rnnoise_model);
    const char *at = mf_rnnoise_model;
    while (left > 0) {
        ssize_t wrote = write(fd, at, left);
        if (wrote < 0 && errno == EINTR) continue;
        if (wrote <= 0) break;
        at += wrote, left -= (size_t)wrote;
    }
    if (close(fd) == 0 && left == 0) return 1;
    unlink(path);
    return 0;
}

// RNNoise runs at 48 kHz, so the graph resamples to it and back. An empty path is the built-in model.
Denoise *mf_dn_open(int32_t rate, const char *model, double mix) {
    Denoise *d = av_mallocz(sizeof *d);
    AVFilterContext *up = NULL, *dn = NULL, *down = NULL, *fmt = NULL;
    char args[128], text[16], own[1024] = "";
    av_log_set_level(AV_LOG_ERROR);
    d->graph = avfilter_graph_alloc();
    d->out = av_frame_alloc();
    d->rate = rate;
    snprintf(args, sizeof args, "sample_rate=%d:sample_fmt=flt:channel_layout=stereo:time_base=1/%d", rate, rate);
    snprintf(text, sizeof text, "%d", rate);
    int ok = make_filter(d, &d->src, "abuffer", "in", args) && make_filter(d, &up, "aresample", "up", "48000") &&
             make_filter(d, &down, "aresample", "down", text) &&
             make_filter(d, &fmt, "aformat", "fmt", "sample_fmts=flt:channel_layouts=stereo") &&
             make_filter(d, &d->sink, "abuffersink", "out", NULL);
    // Set as an option, so the model path needs no escaping.
    if (ok && !*model) {
        ok = write_model(own, sizeof own);
        if (!ok) own[0] = 0;
        model = own;
    }
    if (ok) {
        dn = avfilter_graph_alloc_filter(d->graph, avfilter_get_by_name("arnndn"), "dn");
        ok = dn && av_opt_set(dn, "model", model, AV_OPT_SEARCH_CHILDREN) >= 0 &&
             av_opt_set_double(dn, "mix", mix, AV_OPT_SEARCH_CHILDREN) >= 0 && avfilter_init_str(dn, NULL) >= 0;
    }
    if (*own) unlink(own);
    ok = ok && avfilter_link(d->src, 0, up, 0) >= 0 && avfilter_link(up, 0, dn, 0) >= 0 && avfilter_link(dn, 0, down, 0) >= 0 &&
         avfilter_link(down, 0, fmt, 0) >= 0 && avfilter_link(fmt, 0, d->sink, 0) >= 0 && avfilter_graph_config(d->graph, NULL) >= 0;
    if (ok) return d;
    mf_dn_close(d);
    return NULL;
}

void mf_dn_mix(Denoise *d, double mix) {
    char value[32];
    snprintf(value, sizeof value, "%.17g", mix);
    avfilter_graph_send_command(d->graph, "dn", "mix", value, NULL, 0, 0);
}

int32_t mf_dn_push(Denoise *d, const float *stereo, size_t samples) {
    AVFrame *in = av_frame_alloc();
    in->format = AV_SAMPLE_FMT_FLT;
    in->sample_rate = d->rate;
    av_channel_layout_default(&in->ch_layout, 2);
    in->nb_samples = (int)(samples / 2);
    in->pts = d->pts;
    d->pts += in->nb_samples;
    int ok = av_frame_get_buffer(in, 0) >= 0;
    if (ok) {
        memcpy(in->data[0], stereo, samples * sizeof(float));
        ok = av_buffersrc_add_frame(d->src, in) >= 0;
    }
    av_frame_free(&in);
    return ok;
}

// Samples in the next output frame, or 0 when none is ready.
int32_t mf_dn_next(Denoise *d) {
    av_frame_unref(d->out);
    return av_buffersink_get_frame(d->sink, d->out) >= 0 ? d->out->nb_samples * 2 : 0;
}

void mf_dn_take(Denoise *d, float *dst, size_t samples) { memcpy(dst, d->out->data[0], samples * sizeof(float)); }
