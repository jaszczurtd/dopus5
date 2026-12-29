/* The scroll bars of a GTK theme in a skin of AxRT: dopus-dialog
   --scrollbar-theme on a fixture skin with two fixture GTK themes, one
   without and one with stepper buttons. Checks the images of each state,
   the tiles and keys of System/Config, the case of the names of the source
   skin, the files it keeps, the second skin of the look GTK, the cache and
   the failures.

   scrollbar-theme <dopus-dialog> <empty directory>; needs a display. */
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <utime.h>

/* The bars drawn for the borders with gadgets of the fixture skin (24 and
   20 pixels), 85 percent as thick; different, so that the test tells the
   vertical and horizontal bars apart */
#define RIGHT 20
#define BOTTOM 17

/* The frame of the junction in the fixture theme */
#define FRAME 0xf02020

/* GTK draws steppers unless a theme turns them off, as Adwaita does */
static const char bars_css[] =
	"scrollbar { -GtkScrollbar-has-backward-stepper: false;"
	" -GtkScrollbar-has-forward-stepper: false; }\n"
	"scrollbar trough { background-color: #405060; }\n"
	"scrollbar trough:backdrop { background-color: #304050; }\n"
	"scrollbar slider { background-color: #a0b0c0; border: 2px solid #ffffff; }\n"
	"scrollbar slider:active { background-color: #d01010; }\n"
	"scrollbar slider:backdrop { background-color: #808080; }\n"
	"scrollbar.vertical slider { min-height: 30px; }\n"
	"scrollbar.horizontal slider { min-width: 20px; }\n"
	"scrolledwindow junction { background-color: #20f020; border: 1px solid #f02020; }\n"
	"scrolledwindow junction:backdrop { background-color: #109010; }\n";

static const char steppers_css[] =
	"scrollbar { -GtkScrollbar-has-backward-stepper: true;"
	" -GtkScrollbar-has-forward-stepper: true; }\n"
	"scrollbar button { background-color: #0000ff; color: #ffff00; }\n"
	"scrollbar button:active { background-color: #ff00ff; }\n";

/* Colours of a window, its list and a tooltip; the text of the window lets
   half of the background through */
static const char colours_css[] =
	"@define-color borders #803020;\n"
	"window { background-color: #f0f0e0; color: rgba(0, 0, 0, 0.5); }\n"
	"button { background: #c0ffc0; }\n"
	"treeview.view { background-color: #fff0f0; color: #101010; }\n"
	"treeview.view:selected { background-color: #2040a0; color: #ffff00; }\n"
	"treeview.view header button { background: #e0e0ff; }\n"
	"tooltip { background-color: #302010; }\n"
	"tooltip label { color: #e0d0c0; }\n";

static const char source_config[] =
	"/* fixture */\n"
	"BaseColors = 0x005b7fa1 0x00cfcfcf\n"
	"RightBorderGads = 24\n"
	"BottomBorderGads = 20\n"
	"ContainerTop = 0 5\n"
	"KnobTop = 0 5\n"
	"ScrollArrows = Maybe\n"
	"BarHeight = 31\n";

/* Files of the source skin the generator keeps, in its case */
static const char *const kept[][2] = {{"System/arrowup/default", "arrow up"},
									  {"System/arrowleft/default", "arrow left"},
									  {"System/close/default", "close"},
									  {"images/top.png", "top"}};

static char *helper, *cache, *source;

static void write_file(const char *root, const char *relative, const char *data)
{
	g_autofree char *path = g_build_filename(root, relative, NULL);
	g_autofree char *dir = g_path_get_dirname(path);

	g_assert_cmpint(g_mkdir_with_parents(dir, 0755), ==, 0);
	g_assert_true(g_file_set_contents(path, data, -1, NULL));
}

static char *read_file(const char *root, const char *relative)
{
	g_autofree char *path = g_build_filename(root, relative, NULL);
	char *data = NULL;

	if (!g_file_get_contents(path, &data, NULL, NULL))
		g_error("missing %s", path);
	return data;
}

static gboolean exists(const char *root, const char *relative)
{
	g_autofree char *path = g_build_filename(root, relative, NULL);

	return g_file_test(path, G_FILE_TEST_EXISTS);
}

/* The helper with the GTK theme <theme> (NULL: no display) on the skin
   <skin>; its exit status, its output in *out */
static int run(const char *theme, const char *skin, char **out)
{
	char *args[] = {helper, "--scrollbar-theme", cache, (char *)skin, NULL};
	g_auto(GStrv) env = g_get_environ();
	int status;

	if (theme)
		env = g_environ_setenv(env, "GTK_THEME", theme, TRUE);
	else
	{
		env = g_environ_unsetenv(env, "DISPLAY");
		env = g_environ_unsetenv(env, "WAYLAND_DISPLAY");
	}
	if (!g_spawn_sync(NULL, args, env, G_SPAWN_DEFAULT, NULL, NULL, out, NULL, &status, NULL))
		g_error("cannot start %s", helper);
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* The skin made for <theme>: the directory the helper prints */
static char *make_skin(const char *theme)
{
	g_autofree char *out = NULL;
	char *skin;

	g_assert_cmpint(run(theme, source, &out), ==, 0);
	g_assert_true(g_str_has_suffix(out, "\n"));
	skin = g_strndup(out, strlen(out) - 1);
	g_assert_true(g_str_has_prefix(skin, cache));
	g_assert_cmpint(strlen(skin), ==, strlen(cache) + strlen("/scrollbars-") + 16);
	g_assert_true(g_str_has_prefix(skin + strlen(cache), "/scrollbars-"));
	g_assert_true(g_file_test(skin, G_FILE_TEST_IS_DIR));
	return skin;
}

static GdkPixbuf *image(const char *skin, const char *relative, int width, int height)
{
	g_autofree char *path = g_build_filename(skin, relative, NULL);
	GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file(path, NULL);

	if (!pixbuf)
		g_error("no image %s", path);
	if (gdk_pixbuf_get_width(pixbuf) != width || gdk_pixbuf_get_height(pixbuf) != height)
		g_error("%s is %dx%d, expected %dx%d",
				relative,
				gdk_pixbuf_get_width(pixbuf),
				gdk_pixbuf_get_height(pixbuf),
				width,
				height);
	return pixbuf;
}

static void pixel(GdkPixbuf *pixbuf, const char *what, int x, int y, guint32 rgb)
{
	int channels = gdk_pixbuf_get_n_channels(pixbuf);
	const guchar *p = gdk_pixbuf_read_pixels(pixbuf) + y * gdk_pixbuf_get_rowstride(pixbuf) + x * channels;
	guint32 found = (guint32)p[0] << 16 | (guint32)p[1] << 8 | p[2];

	if (found != rgb || (channels == 4 && p[3] != 255))
		g_error("%s at %d,%d: %06x alpha %d, expected %06x", what, x, y, found, channels == 4 ? p[3] : 255, rgb);
}

/* The size gadget of state <state> in <corner>: the junction <rgb> in its
   whole frame, with the stripes of the resize grip at its bottom right and
   without another frame around them. Inside the frame of 1 pixel the grip
   is a square of 7 tenths of the inside, a tenth and a pixel away from the
   right and bottom edges; its stripes reach a pixel beyond the square */
static void grip(GdkPixbuf *corner, const char *what, int state, guint32 rgb)
{
	int channels = gdk_pixbuf_get_n_channels(corner), size = MIN(RIGHT, BOTTOM) - 2, stripes = 0, x, y;
	int side = size * 7 / 10, inset = size / 10 + 1, left = RIGHT - 1 - inset - side - 1,
		top = BOTTOM - 1 - inset - side - 1;

	for (x = 0; x < RIGHT; x++)
	{
		pixel(corner, what, state * RIGHT + x, 0, FRAME);
		pixel(corner, what, state * RIGHT + x, BOTTOM - 1, FRAME);
	}
	for (y = 0; y < BOTTOM; y++)
	{
		pixel(corner, what, state * RIGHT, y, FRAME);
		pixel(corner, what, state * RIGHT + RIGHT - 1, y, FRAME);
	}
	pixel(corner, what, state * RIGHT + 1, 1, rgb);
	for (y = 1; y < BOTTOM - 1; y++)
		for (x = 1; x < RIGHT - 1; x++)
		{
			const guchar *p =
				gdk_pixbuf_read_pixels(corner) + y * gdk_pixbuf_get_rowstride(corner) + (state * RIGHT + x) * channels;
			guint32 found = (guint32)p[0] << 16 | (guint32)p[1] << 8 | p[2];

			if (found == rgb)
				continue;
			if (found == FRAME || x < left || y < top)
				g_error("%s at %d,%d: %06x outside the stripes of the grip from %d,%d", what, x, y, found, left, top);
			stripes++;
		}
	if (stripes < size)
		g_error("%s: %d pixels of the grip, expected %d or more", what, stripes, size);
}

/* The lines of <config> that start with "<key> " */
static int key_lines(const char *config, const char *key, const char *expected)
{
	g_auto(GStrv) lines = g_strsplit(config, "\n", -1);
	size_t length = strlen(key);
	int count = 0, i;

	for (i = 0; lines[i]; i++)
		if (!strncmp(lines[i], key, length) && lines[i][length] == ' ')
		{
			count++;
			if (expected && strcmp(lines[i], expected))
				g_error("%s, expected %s", lines[i], expected);
		}
	return count;
}

static void config_line(const char *config, const char *line)
{
	g_autofree char *key = g_strndup(line, strcspn(line, " "));

	if (key_lines(config, key, line) != 1)
		g_error("not one line %s in System/Config:\n%s", line, config);
}

/* The skin of the theme without steppers */
static void check_bars(const char *skin)
{
	g_autofree char *config = read_file(skin, "System/Config");
	guint i;

	// The keys of the scroll bars replace those of the source, the rest stays
	config_line(config, "RightBorderGads = 20");
	config_line(config, "BottomBorderGads = 17");
	config_line(config, "ScrollArrows = No");
	config_line(config, "ContainerTop = 0 1");
	config_line(config, "ContainerVertTile = 1 1");
	config_line(config, "ContainerBottom = 2 1");
	config_line(config, "ContainerLeft = 0 1");
	config_line(config, "KnobTop = 0 2");
	config_line(config, "KnobTileTop = 2 1");
	config_line(config, "KnobVertGripper = 2 1");
	config_line(config, "KnobBottom = 3 2");
	config_line(config, "KnobLeft = 0 2");
	config_line(config, "KnobRight = 3 2");
	// the shortest slider, with its border of 2 pixels at both ends
	config_line(config, "KnobMinHeight = 34");
	config_line(config, "KnobMinWidth = 24");
	config_line(config, "BaseColors = 0x005b7fa1 0x00cfcfcf");
	config_line(config, "BarHeight = 31");

	// Background: active and inactive window; vertical side by side
	g_autoptr(GdkPixbuf) container = image(skin, "System/Container/Vertical", 2 * RIGHT, 3);
	pixel(container, "vertical background", RIGHT / 2, 1, 0x405060);
	pixel(container, "inactive vertical background", RIGHT + RIGHT / 2, 1, 0x304050);
	g_autoptr(GdkPixbuf) hcontainer = image(skin, "System/Container/Horizontal", 3, 2 * BOTTOM);
	pixel(hcontainer, "horizontal background", 1, BOTTOM / 2, 0x405060);
	pixel(hcontainer, "inactive horizontal background", 1, BOTTOM + BOTTOM / 2, 0x304050);

	// Slider: normal, pressed, inactive window; its border in the end tiles,
	// in the case of the source directory System/knob
	g_assert_false(exists(skin, "System/Knob"));
	g_autoptr(GdkPixbuf) knob = image(skin, "System/knob/Vertical", 3 * RIGHT, 5);
	pixel(knob, "slider", RIGHT / 2, 2, 0xa0b0c0);
	pixel(knob, "pressed slider", RIGHT + RIGHT / 2, 2, 0xd01010);
	pixel(knob, "inactive slider", 2 * RIGHT + RIGHT / 2, 2, 0x808080);
	pixel(knob, "slider border", RIGHT / 2, 0, 0xffffff);
	pixel(knob, "slider border", RIGHT / 2, 4, 0xffffff);
	pixel(knob, "slider border", 0, 2, 0xffffff);
	g_autoptr(GdkPixbuf) hknob = image(skin, "System/knob/Horizontal", 5, 3 * BOTTOM);
	pixel(hknob, "horizontal slider", 2, BOTTOM / 2, 0xa0b0c0);
	pixel(hknob, "pressed horizontal slider", 2, BOTTOM + BOTTOM / 2, 0xd01010);
	pixel(hknob, "inactive horizontal slider", 2, 2 * BOTTOM + BOTTOM / 2, 0x808080);

	// The corner with the resize grip as the size gadget: normal, selected,
	// inactive, unused
	g_assert_false(exists(skin, "System/Size"));
	g_autoptr(GdkPixbuf) corner = image(skin, "System/size/default", 4 * RIGHT, BOTTOM);
	grip(corner, "corner", 0, 0x20f020);
	grip(corner, "selected corner", 1, 0x20f020);
	grip(corner, "inactive corner", 2, 0x109010);

	// Without steppers the arrows of the source stay, as other files do
	for (i = 0; i < G_N_ELEMENTS(kept); i++)
	{
		g_autofree char *data = read_file(skin, kept[i][0]);

		g_assert_cmpstr(data, ==, kept[i][1]);
	}
	g_assert_false(exists(skin, "System/ArrowDown"));
}

/* The skin of the theme with steppers: the arrows drawn as its buttons */
static void check_steppers(const char *skin)
{
	g_autofree char *config = read_file(skin, "System/Config");
	g_autofree char *close = read_file(skin, "System/close/default");

	config_line(config, "ScrollArrows = Yes");
	g_assert_cmpstr(close, ==, "close");
	g_assert_false(exists(skin, "System/ArrowUp"));
	g_autoptr(GdkPixbuf) up = image(skin, "System/arrowup/default", 4 * RIGHT, RIGHT);
	pixel(up, "arrow up", 1, 1, 0x0000ff);
	pixel(up, "pressed arrow up", RIGHT + 1, 1, 0xff00ff);
	g_autoptr(GdkPixbuf) down = image(skin, "System/ArrowDown/Default", 4 * RIGHT, RIGHT);
	pixel(down, "arrow down", 1, 1, 0x0000ff);
	g_autoptr(GdkPixbuf) left = image(skin, "System/arrowleft/default", 4 * BOTTOM, BOTTOM);
	pixel(left, "arrow left", 1, 1, 0x0000ff);
	pixel(left, "pressed arrow left", BOTTOM + 1, 1, 0xff00ff);
	g_autoptr(GdkPixbuf) right = image(skin, "System/ArrowRight/Default", 4 * BOTTOM, BOTTOM);
	pixel(right, "arrow right", 1, 1, 0x0000ff);
}

/* The skin of the look GTK has the same scroll bars, window frames in the
   colour of the window (the last line of a key counts) and the colours for
   the listers; the skin of the other looks has none of them */
static void check_look(const char *skin)
{
	g_autofree char *look = g_build_filename(skin, "GTK", NULL);
	g_autofree char *config = read_file(look, "System/Config");
	g_autofree char *plain = read_file(skin, "System/Config");
	g_autofree char *arrow = read_file(look, "System/arrowup/default");
	g_autoptr(GdkPixbuf) title = image(look, "System/Titlebar/Default", 286, 62);
	g_autoptr(GdkPixbuf) knob = image(look, "System/knob/Vertical", 3 * RIGHT, 5);
	const char *base = g_strrstr(config, "BaseColors");

	config_line(config, "ListerColours = fff0f0 101010 2040a0 ffff00 f0f0e0 787870 803020 e0e0ff c0ffc0 302010 e0d0c0");
	g_assert_true(g_str_has_prefix(base, "BaseColors = 0x00f0f0e0 0x00f0f0e0\n"));
	config_line(config, "RightBorderGads = 20");
	pixel(title, "top edge", 100, 61, 0xf0f0e0);
	pixel(knob, "slider", RIGHT / 2, 2, 0xa0b0c0);
	g_assert_cmpstr(arrow, ==, "arrow up");

	config_line(plain, "BaseColors = 0x005b7fa1 0x00cfcfcf");
	g_assert_cmpint(key_lines(plain, "ListerColours", NULL), ==, 0);
	g_assert_false(exists(skin, "System/Titlebar"));
}

static void old_entry(const char *name, time_t age)
{
	g_autofree char *path = g_build_filename(cache, name, NULL);
	struct utimbuf times;

	g_assert_cmpint(g_mkdir(path, 0700), ==, 0);
	times.actime = times.modtime = time(NULL) - age;
	g_assert_cmpint(utime(path, &times), ==, 0);
}

int main(int argc, char **argv)
{
	if (argc != 3)
		return 2;
	helper = argv[1];
	g_autofree char *data = g_build_filename(argv[2], "data", NULL);
	g_autofree char *broken = g_build_filename(argv[2], "broken", NULL);
	g_autofree char *steppers = g_strconcat(bars_css, steppers_css, NULL);
	g_autofree char *colours = g_strconcat(bars_css, colours_css, NULL);
	g_autofree char *out = NULL;
	guint i;

	cache = g_build_filename(argv[2], "cache", NULL);
	source = g_build_filename(argv[2], "skin", NULL);
	g_assert_true(g_setenv("XDG_DATA_HOME", data, TRUE));
	write_file(data, "themes/dopus-test-bars/gtk-3.0/gtk.css", bars_css);
	write_file(data, "themes/dopus-test-steppers/gtk-3.0/gtk.css", steppers);
	write_file(data, "themes/dopus-test-colours/gtk-3.0/gtk.css", colours);
	write_file(source, "System/Config", source_config);
	write_file(source, "System/knob/Vertical", "knob");
	write_file(source, "System/size/default", "size");
	for (i = 0; i < G_N_ELEMENTS(kept); i++)
		write_file(source, kept[i][0], kept[i][1]);

	// The theme without steppers; the same skin stays for the same theme
	g_autofree char *bars = make_skin("dopus-test-bars");
	check_bars(bars);
	g_autofree char *again = make_skin("dopus-test-bars");
	g_assert_cmpstr(again, ==, bars);

	// Another theme replaces the skin and what other generators left over
	g_autofree char *coloured = make_skin("dopus-test-colours");
	check_look(coloured);
	old_entry(".scrollbars-left", 3600);
	old_entry(".scrollbars-running", 0);
	old_entry("scrollbars-0000000000000000", 0);
	old_entry("other", 3600);
	g_autofree char *stepped = make_skin("dopus-test-steppers");
	g_assert_cmpstr(stepped, !=, coloured);
	check_steppers(stepped);
	g_assert_false(g_file_test(bars, G_FILE_TEST_EXISTS));
	g_assert_false(g_file_test(coloured, G_FILE_TEST_EXISTS));
	g_assert_false(exists(cache, ".scrollbars-left"));
	g_assert_true(exists(cache, ".scrollbars-running"));
	g_assert_false(exists(cache, "scrollbars-0000000000000000"));
	g_assert_true(exists(cache, "other"));
	g_autofree char *source_data = read_file(source, "System/Config");
	g_assert_cmpstr(source_data, ==, source_config);

	// Failures: no skin, no border with gadgets, no display, no arguments
	g_assert_cmpint(g_mkdir(broken, 0755), ==, 0);
	g_assert_cmpint(run("dopus-test-bars", broken, &out), ==, 1);
	g_assert_cmpstr(out, ==, "");
	g_clear_pointer(&out, g_free);
	write_file(broken, "System/Config", "RightBorderGads = 4\nBottomBorderGads = 20\n");
	g_assert_cmpint(run("dopus-test-bars", broken, &out), ==, 1);
	g_assert_cmpstr(out, ==, "");
	g_clear_pointer(&out, g_free);
	g_assert_cmpint(run(NULL, source, &out), ==, 1);
	g_assert_cmpstr(out, ==, "");
	g_clear_pointer(&out, g_free);
	char *usage[] = {helper, "--scrollbar-theme", cache, NULL};
	int status;
	g_assert_true(g_spawn_sync(NULL, usage, NULL, G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL, &status, NULL));
	g_assert_true(WIFEXITED(status) && WEXITSTATUS(status) == 2);
	g_assert_true(g_file_test(stepped, G_FILE_TEST_IS_DIR));

	printf("result: PASS\n");
	g_free(cache);
	g_free(source);
	return 0;
}
