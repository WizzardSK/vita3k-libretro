#!/bin/sh
# Switch 2 (libounce): FFmpeg 7.1 (the version of external/ffmpeg/include)
# with what Vita3K uses, as external/ffmpeg's prebuilts have it
# (ffmpeg-core's ffmpeg.patch). Built in the libounce image after
# switch2vars.sh; installs into $1.
set -e
PREFIX=$1
[ -f "$PREFIX/lib/libavcodec.a" ] && exit 0
SRC=$(mktemp -d)
git clone -q --depth 1 -b n7.1 https://github.com/FFmpeg/FFmpeg.git "$SRC/ffmpeg"
cd "$SRC/ffmpeg"
./configure --prefix="$PREFIX" \
	--enable-cross-compile --cross-prefix=aarch64-none-elf- --arch=aarch64 --target-os=none \
	--extra-cflags="$CFLAGS $CPPFLAGS -fPIC -fvisibility=hidden -ftls-model=global-dynamic -mtls-dialect=trad -D__SWITCH__ -D__SWITCH2__" --extra-ldflags="$LDFLAGS" --extra-libs="$LIBS" \
	--enable-pic --enable-static --disable-shared --disable-doc --disable-programs \
	--disable-autodetect --disable-network --disable-debug --enable-pthreads \
	--disable-everything \
	--enable-decoder=aac --enable-decoder=aac_latm --enable-decoder=atrac3 --enable-decoder=atrac3p --enable-decoder=atrac9 --enable-decoder=mp3 --enable-decoder=pcm_s16le --enable-decoder=pcm_s8 \
	--enable-decoder=h264 --enable-decoder=mpeg4 --enable-decoder=mpeg2video --enable-decoder=mjpeg --enable-decoder=mjpegb \
	--enable-encoder=pcm_s16le --enable-encoder=ffv1 --enable-encoder=mpeg4 --enable-encoder=mjpeg \
	--enable-muxer=avi \
	--enable-demuxer=h264 --enable-demuxer=m4v --enable-demuxer=mp3 --enable-demuxer=mpegvideo --enable-demuxer=mpegps --enable-demuxer=mjpeg --enable-demuxer=mov --enable-demuxer=avi --enable-demuxer=aac --enable-demuxer=pmp --enable-demuxer=oma --enable-demuxer=pcm_s16le --enable-demuxer=pcm_s8 --enable-demuxer=wav \
	--enable-parser=h264 --enable-parser=mpeg4video --enable-parser=mpegaudio --enable-parser=mpegvideo --enable-parser=mjpeg --enable-parser=aac --enable-parser=aac_latm \
	--enable-protocol=file --enable-bsf=mjpeg2jpeg \
	--enable-avcodec --enable-avformat --enable-avfilter --enable-swscale --enable-swresample --enable-avutil \
	> "$SRC/configure.log" 2>&1 || { tail -40 "$SRC/configure.log"; tail -60 ffbuild/config.log; exit 1; }
make -j"$(nproc)" > "$SRC/make.log" 2>&1 || { grep -E "error|Error" "$SRC/make.log" | head -40; exit 1; }
make install > /dev/null
ls -la "$PREFIX/lib"
