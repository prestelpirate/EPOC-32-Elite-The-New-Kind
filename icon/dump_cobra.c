/* Dumps the game's own Cobra Mk III wireframe (points, edges, edge face-pairs, face normals) as JSON for the icon renderer. */
#include <stdio.h>
#include "shipdata.h"
int main(void)
{
	struct ship_data *s = &cobra3a_data;
	int i;
	printf("{\"points\":[");
	for (i = 0; i < s->num_points; i++) printf("%s[%d,%d,%d]", i ? "," : "", s->points[i].x, s->points[i].y, s->points[i].z);
	printf("],\"lines\":[");
	for (i = 0; i < s->num_lines; i++) printf("%s[%d,%d,%d,%d]", i ? "," : "", s->lines[i].start_point, s->lines[i].end_point, s->lines[i].face1, s->lines[i].face2);
	printf("],\"normals\":[");
	for (i = 0; i < s->num_faces; i++) printf("%s[%d,%d,%d]", i ? "," : "", s->normals[i].x, s->normals[i].y, s->normals[i].z);
	printf("]}\n");
	return 0;
}
