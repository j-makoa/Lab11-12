/*
 * mandel.c
 * CPE-2600 Lab 12 - Multiprocessing
 * Date: 11/10/2026
 * Author: Jim Luzano-Belfield
 *
 * Generates a Mandelbrot set image and saves it as a JPEG file.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <math.h>
#include <pthread.h>
#include "jpegrw.h"

#define MIN_THREADS 1
#define MAX_THREADS 20

/*
Everything one worker thread needs to compute its band of the image.
A pthread start routine only takes a single void* argument, so main
fills in one of these per thread and passes a pointer to it.
*/
typedef struct {
	imgRawImage *img;     // shared image; each thread writes only its own rows
	double xmin, xmax;    // Mandelbrot-space bounds of the whole image
	double ymin, ymax;
	int max;              // max iterations per point
	int row_start;        // first row this thread computes (inclusive)
	int row_end;          // last row this thread computes (exclusive)
} thread_args_t;

// local routines
static int iteration_to_color( int i, int max );
static int iterations_at_point( double x, double y, int max );
static void compute_image( imgRawImage *img, double xmin, double xmax,
									double ymin, double ymax, int max, int nthreads );
static void *compute_region( void *arg );
static void show_help();


int main( int argc, char *argv[] )
{
	int c;   // getopt returns an int (-1 at the end), so c must be an int

	// These are the default configuration values used
	// if no command line arguments are given.
	const char *outfile = "mandel.jpg";
	double xcenter = 0;
	double ycenter = 0;
	double xscale = 4;
	double yscale = 0; // calc later
	int    image_width = 1000;
	int    image_height = 1000;
	int    max = 1000;
	int    nthreads = 1;

	// For each command line argument given,
	// override the appropriate configuration value.

	while((c = getopt(argc,argv,"x:y:s:W:H:m:o:t:h"))!=-1) {
		switch(c)
		{
			case 'x':
				xcenter = atof(optarg);
				break;
			case 'y':
				ycenter = atof(optarg);
				break;
			case 's':
				xscale = atof(optarg);
				break;
			case 'W':
				image_width = atoi(optarg);
				break;
			case 'H':
				image_height = atoi(optarg);
				break;
			case 'm':
				max = atoi(optarg);
				break;
			case 'o':
				outfile = optarg;
				break;
			case 't':
				nthreads = atoi(optarg);
				break;
			case 'h':
				show_help();
				exit(1);
				break;
		}
	}

	// The thread count must be within the supported range
	if(nthreads < MIN_THREADS || nthreads > MAX_THREADS) {
		fprintf(stderr, "mandel: number of threads must be between %d and %d\n",
		        MIN_THREADS, MAX_THREADS);
		exit(1);
	}

	// Calculate y scale based on x scale (settable) and image sizes in X and Y (settable)
	yscale = xscale / image_width * image_height;

	// Display the configuration of the image.
	printf("mandel: x=%lf y=%lf xscale=%lf yscale=%1f max=%d threads=%d outfile=%s\n",
	       xcenter,ycenter,xscale,yscale,max,nthreads,outfile);

	// Create a raw image of the appropriate size.
	imgRawImage* img = initRawImage(image_width,image_height);

	// Fill it with a black
	setImageCOLOR(img,0);

	// Compute the Mandelbrot image
	compute_image(img,xcenter-xscale/2,xcenter+xscale/2,ycenter-yscale/2,ycenter+yscale/2,max,nthreads);

	// Save the image in the stated file.
	storeJpegImageFile(img,outfile);

	// free the mallocs
	freeRawImage(img);

	return 0;
}




/*
Return the number of iterations at point x, y
in the Mandelbrot space, up to a maximum of max.
*/

int iterations_at_point( double x, double y, int max )
{
	double x0 = x;
	double y0 = y;

	int iter = 0;

	while( (x*x + y*y <= 4) && iter < max ) {

		double xt = x*x - y*y + x0;
		double yt = 2*x*y + y0;

		x = xt;
		y = yt;

		iter++;
	}

	return iter;
}

/*
Compute an entire Mandelbrot image, writing each point to the given bitmap.
Scale the image to the range (xmin-xmax,ymin-ymax), limiting iterations to "max".

The rows of the image are split into nthreads horizontal bands of nearly
equal height (the first height % nthreads bands get one extra row). Each
band is computed by its own thread. Every pixel depends only on its own
coordinates, and no two threads write the same row, so no locking is
needed. The calling thread waits for all workers with pthread_join before
returning, so the image is complete when this function returns.
*/

void compute_image(imgRawImage* img, double xmin, double xmax, double ymin, double ymax, int max, int nthreads )
{
	int height = img->height;

	// never use more threads than there are rows
	if(nthreads > height) {
		nthreads = height;
	}

	pthread_t threads[MAX_THREADS];
	thread_args_t args[MAX_THREADS];   // one argument struct per thread

	int base  = height / nthreads;     // rows every band gets
	int extra = height % nthreads;     // leftover rows, one each to the first bands
	int row   = 0;
	int started[MAX_THREADS];          // 1 if threads[t] was created and must be joined

	for(int t = 0; t < nthreads; t++) {

		int rows = base + (t < extra ? 1 : 0);

		args[t].img       = img;
		args[t].xmin      = xmin;
		args[t].xmax      = xmax;
		args[t].ymin      = ymin;
		args[t].ymax      = ymax;
		args[t].max       = max;
		args[t].row_start = row;
		args[t].row_end   = row + rows;
		row += rows;

		int err = pthread_create(&threads[t], NULL, compute_region, &args[t]);
		if(err != 0) {
			// could not start a thread: compute this band here instead
			fprintf(stderr, "mandel: pthread_create: %s\n", strerror(err));
			compute_region(&args[t]);
			started[t] = 0;
		} else {
			started[t] = 1;
		}
	}

	// Wait for every worker that was started to finish its band
	for(int t = 0; t < nthreads; t++) {
		if(started[t]) {
			pthread_join(threads[t], NULL);
		}
	}
}

/*
Thread start routine. Computes every pixel in rows
[row_start, row_end) of the image described by arg.
*/
static void *compute_region( void *arg )
{
	thread_args_t *a = (thread_args_t *)arg;

	int width = a->img->width;
	int height = a->img->height;

	// For every pixel in this thread's band...

	for(int j = a->row_start; j < a->row_end; j++) {

		for(int i = 0; i < width; i++) {

			// Determine the point in x,y space for that pixel.
			double x = a->xmin + i*(a->xmax - a->xmin)/width;
			double y = a->ymin + j*(a->ymax - a->ymin)/height;

			// Compute the iterations at that point.
			int iters = iterations_at_point(x,y,a->max);

			// Set the pixel in the bitmap.
			setPixelCOLOR(a->img,i,j,iteration_to_color(iters,a->max));
		}
	}

	return NULL;
}


/*
Convert an iteration number to a color.
Points that never escape (iters == max) are inside the set and drawn black.
Everything else gets a smooth color from a cosine palette, so the bands
around the set fade from deep blue through teal and gold instead of gray.
*/
int iteration_to_color( int iters, int max )
{
	if(iters >= max) {
		return 0x000000;
	}

	// t runs 0..1; the square root spreads out the low iteration counts
	// so the outer bands are not all one color
	double t = sqrt((double)iters / max);

	// cosine palette: each channel is a phase-shifted cosine wave
	int r = (int)(255 * (0.5 + 0.5*cos(6.28318 * (t*3.0 + 0.00))));
	int g = (int)(255 * (0.5 + 0.5*cos(6.28318 * (t*3.0 + 0.15))));
	int b = (int)(255 * (0.5 + 0.5*cos(6.28318 * (t*3.0 + 0.30))));

	return (r << 16) | (g << 8) | b;
}


// Show help message
void show_help()
{
	printf("Use: mandel [options]\n");
	printf("Where options are:\n");
	printf("-m <max>    The maximum number of iterations per point. (default=1000)\n");
	printf("-x <coord>  X coordinate of image center point. (default=0)\n");
	printf("-y <coord>  Y coordinate of image center point. (default=0)\n");
	printf("-s <scale>  Scale of the image in Mandlebrot coordinates (X-axis). (default=4)\n");
	printf("-W <pixels> Width of the image in pixels. (default=1000)\n");
	printf("-H <pixels> Height of the image in pixels. (default=1000)\n");
	printf("-o <file>   Set output file. (default=mandel.jpg)\n");
	printf("-t <num>    Number of threads used to compute the image, %d to %d. (default=1)\n",
	       MIN_THREADS, MAX_THREADS);
	printf("-h          Show this help text.\n");
	printf("\nSome examples are:\n");
	printf("mandel -x -0.5 -y -0.5 -s 0.2\n");
	printf("mandel -x -.38 -y -.665 -s .05 -m 100\n");
	printf("mandel -x 0.286932 -y 0.014287 -s .0005 -m 1000 -t 4\n\n");
}
