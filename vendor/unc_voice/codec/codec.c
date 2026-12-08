
#include <stdlib.h>
#include <speex/speex.h>
#include <speex/speex_bits.h>
typedef struct { void *state; SpeexBits bits; int encode; } Codec;
__declspec(dllexport) void * __cdecl UNCCodec_Create(int encode) {
 Codec *c=(Codec*)calloc(1,sizeof(Codec)); int frame=0,quality=6,rate=8000;
 if(!c)return 0;
 c->encode=encode; c->state=encode?speex_encoder_init(&speex_nb_mode):speex_decoder_init(&speex_nb_mode);
 if(!c->state){free(c);return 0;}
 speex_bits_init(&c->bits);
 if(encode){speex_encoder_ctl(c->state,SPEEX_SET_QUALITY,&quality);speex_encoder_ctl(c->state,SPEEX_SET_SAMPLING_RATE,&rate);speex_encoder_ctl(c->state,SPEEX_GET_FRAME_SIZE,&frame);}
 else speex_decoder_ctl(c->state,SPEEX_GET_FRAME_SIZE,&frame);
 if(frame!=160){if(encode)speex_encoder_destroy(c->state);else speex_decoder_destroy(c->state);speex_bits_destroy(&c->bits);free(c);return 0;}
 return c;
}
__declspec(dllexport) void __cdecl UNCCodec_Destroy(void *ptr){Codec*c=(Codec*)ptr;if(!c)return;if(c->encode)speex_encoder_destroy(c->state);else speex_decoder_destroy(c->state);speex_bits_destroy(&c->bits);free(c);}
__declspec(dllexport) int __cdecl UNCCodec_Encode(void *ptr,short *pcm,char *wire){Codec*c=(Codec*)ptr;if(!c||!c->encode||!pcm||!wire)return -1;speex_bits_reset(&c->bits);if(speex_encode_int(c->state,pcm,&c->bits)<0)return -1;return speex_bits_write(&c->bits,wire,255);}
__declspec(dllexport) int __cdecl UNCCodec_Decode(void *ptr,char *wire,int size,short *pcm){Codec*c=(Codec*)ptr;if(!c||c->encode||!wire||!pcm||size<1||size>255)return -1;speex_bits_read_from(&c->bits,wire,size);return speex_decode_int(c->state,&c->bits,pcm);}
