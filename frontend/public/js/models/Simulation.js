import { Quaternion, Vector3 } from 'three';
import { gravityInBall, wheelCommands } from './rotation.js';

const STEP_SECONDS = 0.02;
const FEEDBACK_GAIN = 0.5;
const ANGLE_TOLERANCE = 0.00001;

export class Simulation {
    constructor(parameters, loops) {
        this.parameters = parameters;
        this.loops = loops;
        this.loopIndex = 0;
        this.tick = 0;
        this.orientation = new Quaternion();
        this.velocity = new Vector3();
        this.gravitySum = new Vector3();
        this.loadLoop();
    }

    get time() {
        return this.tick * STEP_SECONDS;
    }

    get finished() {
        return this.time >= this.parameters.t_estimate_s;
    }

    loadLoop() {
        const points = this.loops[this.loopIndex];
        this.path = points.map(point => new Vector3(...point));
        this.segmentIndex = 0;
        this.distanceOnArc = 0;
        this.loopIndex = (this.loopIndex + 1) % this.loops.length;
    }

    updateVelocity(axis, angleStep, reference, gravity) {
        // Kada se kugla okreće, smjer gravitacije u njoj pomiče se suprotno.
        const feedforward = axis.clone().multiplyScalar(-angleStep / STEP_SECONDS);
        const error = new Vector3().crossVectors(reference, gravity);
        const desired = feedforward.addScaledVector(error, FEEDBACK_GAIN);
        desired.applyQuaternion(this.orientation);
        desired.z = 0;

        // Ograničavamo duljinu promjene vektora, ne svaku komponentu zasebno.
        const change = desired.sub(this.velocity);
        change.clampLength(0, this.parameters.w_acc_max * STEP_SECONDS);
        this.velocity.add(change);
    }

    rotateBall() {
        const speed = this.velocity.length();
        if (speed === 0) return;

        const axis = this.velocity.clone().normalize();
        const rotation = new Quaternion().setFromAxisAngle(axis, speed * STEP_SECONDS);
        this.orientation.premultiply(rotation).normalize();
    }

    step() {
        const start = this.path[this.segmentIndex];
        const end = this.path[this.segmentIndex + 1];
        const arcAngle = start.angleTo(end);
        const axis = new Vector3().crossVectors(start, end).normalize();
        const reference = start.clone().applyAxisAngle(axis, this.distanceOnArc);
        const gravity = gravityInBall(this.orientation);
        const remaining = arcAngle - this.distanceOnArc;
        const angleStep = Math.min(remaining, this.parameters.omega_c * STEP_SECONDS);
        this.updateVelocity(axis, angleStep, reference, gravity);

        // Snimka stanja mora ostati ista i nakon iduće promjene orijentacije.
        this.gravitySum.add(gravity);
        const sample = {
            time: this.time,
            orientation: this.orientation.clone(),
            gravity,
            reference,
            frequencies: wheelCommands(this.velocity, this.parameters),
            segment: (this.segmentIndex + 1) + '/' + (this.path.length - 1),
            average: this.gravitySum.length() / (this.tick + 1) + this.parameters.centrifugal_g
        };

        this.rotateBall();
        this.tick++;
        this.distanceOnArc += angleStep;
        if (arcAngle - this.distanceOnArc < ANGLE_TOLERANCE) {
            this.distanceOnArc = 0;
            this.segmentIndex++;
            if (this.segmentIndex === this.path.length - 1) this.loadLoop();
        }
        return sample;
    }
}
