
/*
** Original rdesktop by Matthew Chapman and contributors.
** Amiga port by Martin Blom, Joerg Strohmayer, and contributors.
** Updated by Rene W. Olsen, 2026.
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

/* -*- c-basic-offset: 8 -*-
   rdesktop: A Remote Desktop Protocol client.
   Copyright (C) Matthew Chapman 1999-2007

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
*/

#ifndef RDESKTOP_PROTO_H
#define RDESKTOP_PROTO_H

/* *INDENT-OFF* */
#ifdef __cplusplus
extern "C"
{
#endif
	/* *INDENT-ON* */

	struct timeval;

	/* bitmap.c */
	RD_BOOL bitmap_decompress ( U8 * output, int width, int height, U8 * input, int size, int Bpp );
	/* cache.c */
	void		cache_rebuild_bmpcache_linked_list ( U8 id, S16 * idx, int count );
	void		cache_bump_bitmap ( U8 id, U16 idx, int bump );
	void		cache_evict_bitmap ( U8 id );
	RD_HBITMAP	cache_get_bitmap ( U8 id, U16 idx );
	void		cache_put_bitmap ( U8 id, U16 idx, RD_HBITMAP bitmap );
	void		cache_save_state ( void );
	FONTGLYPH * cache_get_font ( U8 font, U16 character );
	void		cache_put_font ( U8 font, U16 character, U16 offset, U16 baseline, U16 width, U16 height, RD_HGLYPH pixmap );
	DATABLOB *	cache_get_text ( U8 cache_id );
	void		cache_put_text ( U8 cache_id, void * data, int length );
	U8 *		cache_get_desktop ( U32 offset, int cx, int cy, int bytes_per_pixel );
	void		cache_put_desktop ( U32 offset, int cx, int cy, int scanline, int bytes_per_pixel, U8 * data );
	RD_HCURSOR	cache_get_cursor ( U16 cache_idx );
	void		cache_put_cursor ( U16 cache_idx, RD_HCURSOR cursor );
	void		cache_create ( void );
	void		cache_destroy ( void );
	/* channels.c */
	VCHANNEL * channel_register ( char * name, U32 flags, void ( *callback ) ( STREAM ) );
	STREAM	   channel_init ( VCHANNEL * channel, U32 length );
	void	   channel_send ( STREAM s, VCHANNEL * channel );
	void	   channel_process ( STREAM s, U16 mcs_channel );
	void	   channel_reset_state ( void );
	/* cliprdr.c */
	void	cliprdr_send_simple_native_format_announce ( U32 format );
	void	cliprdr_send_native_format_announce ( U8 * formats_data, U32 formats_data_length );
	void	cliprdr_send_data_request ( U32 format );
	void	cliprdr_send_data ( const void * data, U32 length );
	void	cliprdr_set_mode ( const char * optarg );
	RD_BOOL cliprdr_init ( void );
	/* disk.c */
	RD_NTSTATUS disk_query_information ( RD_NTHANDLE handle, U32 info_class, STREAM out );
	RD_NTSTATUS disk_set_information ( RD_NTHANDLE handle, U32 info_class, STREAM in, STREAM out );
	RD_NTSTATUS disk_create_notify ( RD_NTHANDLE handle, U32 info_class );
	RD_NTSTATUS disk_query_volume_information ( RD_NTHANDLE handle, U32 info_class, STREAM out );
	RD_NTSTATUS disk_query_directory ( RD_NTHANDLE handle, U32 info_class, char * pattern, STREAM out );
	/* mppc.c */
	int mppc_expand ( U8 * data, U32 clen, U8 ctype, U32 * roff, U32 * rlen );
	/* iso.c */
	STREAM	iso_init ( int length );
	void	iso_send ( STREAM s );
	STREAM	iso_recv ( U8 * rdpver );
	RD_BOOL iso_connect ( char * server, char * username, const char *domain, const char *password );
	RD_BOOL iso_reconnect ( char * server );
	void	iso_disconnect ( void );
	void	iso_reset_state ( void );
	/* licence.c */
	void licence_process ( STREAM s );
	/* mcs.c */
	STREAM	mcs_init ( int length );
	void	mcs_send_to_channel ( STREAM s, U16 channel );
	void	mcs_send ( STREAM s );
	STREAM	mcs_recv ( U16 * channel, U8 * rdpver );
	RD_BOOL mcs_connect ( STREAM mcs_data );
	RD_BOOL mcs_reconnect ( char * server, STREAM mcs_data );
	void	mcs_disconnect ( void );
	void	mcs_reset_state ( void );
	/* orders.c */
	void process_orders ( STREAM s, U16 num_orders );
	void reset_order_state ( void );
	/* printercache.c */
	int	 printercache_load_blob ( char * printer_name, U8 ** data );
	void printercache_process ( STREAM s );
	/* pstcache.c */
	void	pstcache_touch_bitmap ( U8 cache_id, U16 cache_idx, U32 stamp );
	RD_BOOL pstcache_load_bitmap ( U8 cache_id, U16 cache_idx );
	RD_BOOL pstcache_save_bitmap ( U8 cache_id, U16 cache_idx, U8 * key, U8 width, U8 height, U16 length, U8 * data );
	int		pstcache_enumerate ( U8 id, HASH_KEY * keylist );
	RD_BOOL pstcache_init ( U8 cache_id );
	/* rdesktop.c */
	int		main ( int argc, char * argv[] );
	void	generate_random ( U8 * random );
	void *	xmalloc ( int size );
	void	exit_if_null ( void * ptr );
	char *	xstrdup ( const char * s );
	void *	xrealloc ( void * oldmem, size_t size );
	void	xfree ( void * mem );
	void	error ( char * format, ... );
	void	warning ( char * format, ... );
	void	unimpl ( char * format, ... );
	void	rd_trace ( const char * format, ... );
	void	rd_perror ( const char *operation );
	void	hexdump ( U8 * p, U32 len );
	char *	next_arg ( char * src, char needle );
	void	toupper_str ( char * p );
	RD_BOOL str_startswith ( const char * s, const char * prefix );
	RD_BOOL str_handle_lines ( const char * input, char ** rest, str_handle_lines_t linehandler, void * data );
	RD_BOOL subprocess ( char * const argv[], str_handle_lines_t linehandler, void * data );
	char *	l_to_a ( long N, int base );
	int		load_licence ( U8 ** data );
	void	save_licence ( U8 * data, int length );
	RD_BOOL rd_pstcache_mkdir ( void );
	int		rd_open_file ( char * filename );
	void	rd_close_file ( int fd );
	int		rd_read_file ( int fd, void * ptr, int len );
	int		rd_write_file ( int fd, void * ptr, int len );
	int		rd_lseek_file ( int fd, int offset );
	RD_BOOL rd_lock_file ( int fd, int start, int len );
	/* rdp5.c */
	void rdp5_process ( STREAM s );
	/* rdp.c */
	void	rdp_out_unistr ( STREAM s, char * string, int len );
	int		rdp_in_unistr ( STREAM s, char * string, int str_len, int in_len );
	void	rdp_send_input ( U32 time, U16 message_type, U16 device_flags, U16 param1, U16 param2 );
	void	rdp_send_client_window_status ( int status );
	void	process_colour_pointer_pdu ( STREAM s );
	void	process_cached_pointer_pdu ( STREAM s );
	void	process_system_pointer_pdu ( STREAM s );
	void	process_bitmap_updates ( STREAM s );
	void	process_palette ( STREAM s );
	void	process_disconnect_pdu ( STREAM s, U32 * ext_disc_reason );
	void	rdp_main_loop ( RD_BOOL * deactivated, U32 * ext_disc_reason );
	RD_BOOL rdp_loop ( RD_BOOL * deactivated, U32 * ext_disc_reason );
	RD_BOOL rdp_connect ( char * server, U32 flags, char * domain, char * password, char * command, char * directory );
	RD_BOOL rdp_reconnect ( char * server, U32 flags, char * domain, char * password, char * command, char * directory,
							char * cookie );
	void	rdp_reset_state ( void );
	void	rdp_disconnect ( void );
	/* rdpdr.c */
	int						 get_device_index ( RD_NTHANDLE handle );
	void					 convert_to_unix_filename ( char * filename );
	void					 rdpdr_send_completion ( U32 device, U32 id, U32 status, U32 result, U8 * buffer, U32 length );
	RD_BOOL					 rdpdr_init ( void );
	void					 rdpdr_add_fds ( int * n, fd_set * rfds, fd_set * wfds, struct timeval * tv, RD_BOOL * timeout );
	struct async_iorequest * rdpdr_remove_iorequest ( struct async_iorequest * prev, struct async_iorequest * iorq );
	void					 rdpdr_check_fds ( fd_set * rfds, fd_set * wfds, RD_BOOL timed_out );
	RD_BOOL					 rdpdr_abort_io ( U32 fd, U32 major, RD_NTSTATUS status );
	/* rdpsnd.c */
	void				  rdpsnd_record ( const void * data, U32 size );
	RD_BOOL				  rdpsnd_init ( char * optarg );
	void				  rdpsnd_deinit ( void );
	void				  rdpsnd_show_help ( void );
	void				  rdpsnd_add_fds ( int * n, fd_set * rfds, fd_set * wfds, struct timeval * tv );
	void				  rdpsnd_check_fds ( fd_set * rfds, fd_set * wfds );
	struct audio_packet * rdpsnd_queue_current_packet ( void );
	RD_BOOL				  rdpsnd_queue_empty ( void );
	void				  rdpsnd_queue_next ( U32 completed_in_us );
	int					  rdpsnd_queue_next_tick ( void );
	/* secure.c */
	void	sec_hash_48 ( U8 * out, U8 * in, U8 * salt1, U8 * salt2, U8 salt );
	void	sec_hash_16 ( U8 * out, U8 * in, U8 * salt1, U8 * salt2 );
	void	buf_out_uint32 ( U8 * buffer, U32 value );
	void	sec_sign ( U8 * signature, int siglen, U8 * session_key, int keylen, U8 * data, int datalen );
	void	sec_decrypt ( U8 * data, int length );
	STREAM	sec_init ( U32 flags, int maxlen );
	void	sec_send_to_channel ( STREAM s, U32 flags, U16 channel );
	void	sec_send ( STREAM s, U32 flags );
	RD_BOOL sec_process_mcs_data ( STREAM s );
	STREAM	sec_recv ( U8 * rdpver );
	RD_BOOL sec_connect ( char * server, char * username, const char *domain, const char *password );
	RD_BOOL sec_reconnect ( char * server );
	void	sec_disconnect ( void );
	void	sec_reset_state ( void );
	void	sec_free_keys ( void );
	/* serial.c */
	RD_BOOL serial_get_timeout ( RD_NTHANDLE handle, U32 length, U32 * timeout, U32 * itv_timeout );
	/* tcp.c */
	STREAM	tcp_init ( U32 maxlen );
	void	tcp_send ( STREAM s );
	STREAM	tcp_recv ( STREAM s, U32 length );
	RD_BOOL tcp_connect ( char * server );
	void	tcp_disconnect ( void );
	char *	tcp_get_address ( void );
	void	tcp_reset_state ( void );
	/* amiga_clipboard.c */
	void ui_clip_format_announce ( U8 * data, U32 length );
	void ui_clip_handle_data ( U8 * data, U32 length );
	void ui_clip_request_failed ( void );
	void ui_clip_request_data ( U32 format );
	void ui_clip_sync ( void );
	void ui_clip_set_mode ( const char * optarg );
	/* amiga.c keyboard */
	U32 read_keyboard_state ( void );
	U16 ui_get_numlock_state ( U32 state );
	/* amiga.c display */
	RD_BOOL		  ui_init ( void );
	void		  ui_deinit ( void );
	RD_BOOL		  ui_create_window ( void );
	void		  ui_resize_window ( void );
	void		  ui_destroy_window ( void );
	int			  ui_select ( int rdp_socket );
	void		  ui_move_pointer ( int x, int y );
	RD_HBITMAP	  ui_create_bitmap ( int width, int height, U8 * data );
	void		  ui_paint_bitmap ( int x, int y, int cx, int cy, int width, int height, U8 * data );
	void		  ui_destroy_bitmap ( RD_HBITMAP bmp );
	RD_HGLYPH	  ui_create_glyph ( int width, int height, U8 * data );
	void		  ui_destroy_glyph ( RD_HGLYPH glyph );
	RD_HCURSOR	  ui_create_cursor ( U32 x, U32 y, int width, int height, U8 * andmask, U8 * xormask );
	void		  ui_set_cursor ( RD_HCURSOR cursor );
	void		  ui_destroy_cursor ( RD_HCURSOR cursor );
	void		  ui_set_null_cursor ( void );
	RD_HCOLOURMAP ui_create_colourmap ( COLOURMAP * colours );
	void		  ui_destroy_colourmap ( RD_HCOLOURMAP map );
	void		  ui_set_colourmap ( RD_HCOLOURMAP map );
	void		  ui_set_clip ( int x, int y, int cx, int cy );
	void		  ui_reset_clip ( void );
	void		  ui_bell ( void );
	void		  ui_destblt ( U8 opcode, int x, int y, int cx, int cy );
	void		  ui_patblt ( U8 opcode, int x, int y, int cx, int cy, BRUSH * brush, int bgcolour, int fgcolour );
	void		  ui_screenblt ( U8 opcode, int x, int y, int cx, int cy, int srcx, int srcy );
	void		  ui_memblt ( U8 opcode, int x, int y, int cx, int cy, RD_HBITMAP src, int srcx, int srcy );
	void ui_triblt ( U8 opcode, int x, int y, int cx, int cy, RD_HBITMAP src, int srcx, int srcy, BRUSH * brush, int bgcolour,
					 int fgcolour );
	void ui_line ( U8 opcode, int startx, int starty, int endx, int endy, PEN * pen );
	void ui_rect ( int x, int y, int cx, int cy, int colour );
	void ui_polygon ( U8 opcode, U8 fillmode, RD_POINT * point, int npoints, BRUSH * brush, int bgcolour, int fgcolour );
	void ui_polyline ( U8 opcode, RD_POINT * points, int npoints, PEN * pen );
	void ui_ellipse ( U8 opcode, U8 fillmode, int x, int y, int cx, int cy, BRUSH * brush, int bgcolour, int fgcolour );
	void ui_draw_glyph ( int mixmode, int x, int y, int cx, int cy, RD_HGLYPH glyph, int srcx, int srcy, int bgcolour,
						 int fgcolour );
	void ui_draw_text ( U8 font, U8 flags, U8 opcode, int mixmode, int x, int y, int clipx, int clipy, int clipcx, int clipcy,
						int boxx, int boxy, int boxcx, int boxcy, BRUSH * brush, int bgcolour, int fgcolour, U8 * text,
						U8 length );
	void ui_desktop_save ( U32 offset, int x, int y, int cx, int cy );
	void ui_desktop_restore ( U32 offset, int x, int y, int cx, int cy );
	void ui_begin_update ( void );
	void ui_end_update ( void );
	/* scard.c */
	void scard_lock ( int lock );
	void scard_unlock ( int lock );

/* *INDENT-OFF* */
#ifdef __cplusplus
}
#endif
/* *INDENT-ON* */

#endif
