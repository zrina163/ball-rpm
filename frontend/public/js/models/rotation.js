import { Euler, Quaternion, Vector3 } from 'three';

export const DOWN = new Vector3(0, 0, -1);
export const STEPS_PER_REVOLUTION = 200 * 16;
export const RADIANS_PER_STEP = 2 * Math.PI / STEPS_PER_REVOLUTION;

// Orijentacija opisuje kako se iz sustava kugle prelazi u sustav postolja.
// Smjer "dolje" poznajemo na postolju pa za povratak u kuglu koristimo inverz.
export function gravityInBall(orientation) {
    return DOWN.clone().applyQuaternion(orientation.clone().invert());
}

export function imuSample(time, roll, pitch, yaw) {
    const radians = Math.PI / 180;
    const angles = new Euler(roll * radians, pitch * radians, yaw * radians, 'ZYX');
    const orientation = new Quaternion().setFromEuler(angles);

    return {
        time, roll, pitch, yaw, orientation,
        gravity: gravityInBall(orientation)
    };
}

// USB ispis daje samo est. Najmanjom rotacijom pratimo nagib bez mjerenja yaw kuta.
export function estimateTilt(previous, gravity) {
    const oldDirection = previous?.gravity ?? DOWN;
    const oldPose = previous?.orientation.clone() ?? new Quaternion();
    const correction = new Quaternion().setFromUnitVectors(gravity, oldDirection);
    return oldPose.multiply(correction).normalize();
}

export function wheelCommands(velocity, parameters) {
    const ratio = parameters.r_ball / parameters.r_wheel;
    const projection = Math.cos(parameters.alpha_wheel);
    const frequencies = [];

    for (let wheel = 0; wheel < 3; wheel++) {
        const azimuth = wheel * 2 * Math.PI / 3;
        const component = velocity.x * Math.cos(azimuth) + velocity.y * Math.sin(azimuth);
        const radiansPerSecond = -ratio * projection * component;
        frequencies.push(radiansPerSecond / RADIANS_PER_STEP);
    }
    return frequencies;
}
