/* SPDX-License-Identifier: GPL-3.0-or-later */
/* math.h for the IHU build: kjmp2 asks for cos() while it builds its tables. */
#ifndef ST_MATH_H
#define ST_MATH_H
static double cos(double x)
{
  const double pi = 3.14159265358979323846;
  double t, s;
  int i;
  while (x > pi) x -= 2 * pi;
  while (x < -pi) x += 2 * pi;
  t = x; s = x;
  for (i = 1; i < 14; i++) { t *= -x * x / ((2 * i) * (2 * i + 1)); s += t; }
  /* the series above is sine; cos(x) = sin(x + pi/2) */
  x = x + pi / 2;
  while (x > pi) x -= 2 * pi;
  t = x; s = x;
  for (i = 1; i < 14; i++) { t *= -x * x / ((2 * i) * (2 * i + 1)); s += t; }
  return s;
}
#endif
