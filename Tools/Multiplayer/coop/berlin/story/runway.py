"""Berlin fallback flight. Mirrors AircraftRunwayTakeOff.cpp at a fixed 60 Hz."""
import bisect
import math


def combine(*terms):
    return tuple(sum(scale * point[i] for scale, point in terms) for i in range(3))


def difference(end, start):
    return combine((1, end), (-1, start))


def xyz(point):
    return tuple(point[key] for key in "XYZ")


def vector(point):
    return dict(zip("XYZ", (round(x, 6) for x in point)))


def climb(points, heading):
    tangents = [combine((math.dist(*points[:2]), heading)),
                combine((0.5, difference(points[2], points[0]))),
                (*difference(points[2], points[1])[:2], 0)]
    samples, distances = [points[0]], [0]
    for index in range(2):
        for step in range(1, 257):
            alpha = step / 256
            blend = alpha**2 * (3 - 2*alpha)
            sample = combine((1-blend, points[index]), (blend, points[index+1]),
                             (alpha*(1-alpha)**2, tangents[index]),
                             (alpha**2*(alpha-1), tangents[index+1]))
            distances.append(distances[-1] + math.dist(samples[-1], sample))
            samples.append(sample)
    return samples, distances


def trajectory(route, cruise=2500):
    start, end = xyz(route["RollStart"]), xyz(route["LiftOff"])
    tuning = route["Tuning"]
    pivot = (0, 0, tuning["GroundPivotHeight"])
    length = math.dist(start, end)
    horizontal = math.dist(start[:2], end[:2])
    direction = combine((1/length, difference(end, start)))
    heading = (*combine((1/horizontal, difference(end, start)))[:2], 0)
    curve, distances = climb([combine((1, end), (1, pivot)),
                              *map(xyz, route["ClimbOutPoints"])], heading)
    lift_speed = cruise * tuning["LiftOffSpeedFraction"]
    acceleration = lift_speed**2 / (2 * length)
    speed = distance = 0
    while horizontal * (1 - distance/length) > 6000:
        speed = min(lift_speed, speed + acceleration/60)
        distance += speed/60

    result = []
    for frame in range(541):
        if frame % 6 == 0:
            if distance < length:
                point = combine((1, start), (1, pivot), (distance, direction))
            else:
                along = min(distance-length, distances[-1])
                upper = max(1, bisect.bisect_left(distances, along))
                lower = upper - 1
                alpha = (along-distances[lower]) / (distances[upper]-distances[lower])
                point = combine((1-alpha, curve[lower]), (alpha, curve[upper]))
            result.append(vector(point))
        if distance < length:
            speed = min(lift_speed, speed + acceleration/60)
        else:
            speed = min(cruise, speed + tuning["ClimbAcceleration"]/60)
        distance += speed/60
    return result
