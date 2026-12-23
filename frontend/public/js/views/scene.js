import * as THREE from 'three';
import { OrbitControls } from '../../vendor/three/controls/OrbitControls.js';
import { GLTFLoader } from '../../vendor/three/loaders/GLTFLoader.js';

function setupCamera(canvas, renderer) {
    const camera = new THREE.PerspectiveCamera(36, 1, 0.01, 50);
    camera.up.set(0, 0, 1);
    const controls = new OrbitControls(camera, canvas);
    controls.enablePan = false;
    controls.minDistance = 0.19;
    controls.maxDistance = 2;

    function resetCamera() {
        controls.target.set(0, 0, -0.055);
        const distance = 0.68 / Math.min(1, camera.aspect);
        camera.position.set(0.58, -1, 0.4).normalize().multiplyScalar(distance);
        camera.position.add(controls.target);
        controls.update();
    }

    function resize() {
        const width = canvas.clientWidth;
        const height = canvas.clientHeight;
        if (!width || !height) return;
        camera.aspect = width / height;
        camera.updateProjectionMatrix();
        renderer.setSize(width, height, false);
        resetCamera();
    }

    document.getElementById('home').onclick = resetCamera;
    new ResizeObserver(resize).observe(canvas);
    resize();
    return camera;
}

function addEnvironment(scene) {
    scene.add(new THREE.HemisphereLight(0xffffff, 0x8496b3, 1.65));
    for (const [x, y, z, intensity] of [[3, -4, 6, 2.2], [-4, 3, 2, 1.7]]) {
        const light = new THREE.DirectionalLight(0xffffff, intensity);
        light.position.set(x, y, z);
        scene.add(light);
    }
    const grid = new THREE.GridHelper(3, 60, 0xaabbd0, 0xbacbde);
    grid.rotation.x = Math.PI / 2;
    grid.position.z = -0.178;
    grid.material.transparent = true;
    grid.material.opacity = 0.32;
    scene.add(grid);

    const shadow = new THREE.Mesh(
        new THREE.CircleGeometry(0.136, 100),
        new THREE.MeshBasicMaterial({ color: 0x345071, transparent: true, opacity: 0.14 })
    );
    shadow.position.z = -0.1779;
    scene.add(shadow);
}

async function loadAssembly(scene) {
    const file = await new GLTFLoader().loadAsync('./assets/model.glb');
    const root = file.scene.children[0];
    root.rotation.set(Math.PI, 0, 0);
    scene.add(root);
    root.traverse(part => {
        if (!part.isMesh) return;
        const material = part.material;
        material.metalness = 0;
        material.roughness = 0.53;
        if (material.name.includes('Blue')) material.color.set(0x2858cb);
        if (material.name.includes('White')) material.color.set(0xc0cede);
        if (material.name.includes('Steel')) material.color.set(0x455975);
    });

    // Redoslijed iz našeg CAD izvoza. Pri zamjeni modela provjeri hijerarhiju.
    const wheels = root.children.slice(0, 3);
    const ball = root.children[3];
    scene.attach(ball);
    const initialPose = ball.quaternion.clone();
    const wheelPoses = wheels.map(wheel => wheel.quaternion.clone());

    return function move(orientation, angles) {
        ball.quaternion.copy(orientation).multiply(initialPose);
        wheels.forEach((wheel, index) => {
            wheel.quaternion.copy(wheelPoses[index]);
            wheel.rotateZ(-angles[index]);
        });
    };
}

function addMarkers(scene) {
    const ringPoints = [];
    for (let i = 0; i <= 128; i++) {
        const angle = i * Math.PI / 64;
        ringPoints.push(new THREE.Vector3(0.1005 * Math.cos(angle), 0, 0.1005 * Math.sin(angle)));
    }
    const ring = new THREE.Line(
        new THREE.BufferGeometry().setFromPoints(ringPoints),
        new THREE.LineBasicMaterial({ color: 0xb8deff, transparent: true, opacity: 0.6 })
    );
    const trail = new THREE.Line(new THREE.BufferGeometry(), new THREE.LineBasicMaterial({ color: 0xff9a27 }));
    const marker = new THREE.Mesh(new THREE.SphereGeometry(0.004), new THREE.MeshBasicMaterial({ color: 0xff9a27 }));
    const target = new THREE.Mesh(new THREE.SphereGeometry(0.005), new THREE.MeshBasicMaterial({ color: 0x00a89a }));
    marker.position.z = 0.103;
    scene.add(ring, trail, marker, target);
    let lastPoint;

    return function update(orientation, measurement) {
        const sample = measurement.latest;
        ring.quaternion.copy(orientation);
        trail.quaternion.copy(orientation);
        marker.visible = Boolean(sample) && document.getElementById('trail').checked;
        trail.visible = marker.visible;
        target.visible = marker.visible && Boolean(sample.reference);
        if (target.visible) {
            target.position.copy(sample.reference).applyQuaternion(orientation).multiplyScalar(-0.104);
        }
        if (lastPoint !== measurement.trail.at(-1)) {
            trail.geometry.dispose();
            trail.geometry = new THREE.BufferGeometry().setFromPoints(measurement.trail);
            lastPoint = measurement.trail.at(-1);
        }
    };
}

export async function createScene() {
    const canvas = document.querySelector('canvas');
    const scene = new THREE.Scene();
    const renderer = new THREE.WebGLRenderer({ canvas, alpha: true, antialias: true });
    renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
    const camera = setupCamera(canvas, renderer);
    addEnvironment(scene);
    const move = await loadAssembly(scene);
    const updateMarkers = addMarkers(scene);
    const identity = new THREE.Quaternion();

    return function draw(measurement) {
        if (!canvas.clientWidth) return;
        const orientation = measurement.latest?.orientation ?? identity;
        move(orientation, measurement.wheelAngles);
        updateMarkers(orientation, measurement);
        renderer.render(scene, camera);
    };
}
