'use client';

import { useEffect, useRef, useState } from 'react';
import * as THREE from 'three';
import { GLTFLoader } from 'three/examples/jsm/loaders/GLTFLoader.js';
import { PokoAvatarPreview } from './PokoAvatarPreview';

export type PokoAnimation = 'Poko_Idle' | 'Poko_Wave' | 'Poko_Walk' | 'Poko_Run';

export interface PokoAvatar3DProps {
  headColor: string;
  torsoColor: string;
  armsColor: string;
  legsColor: string;
  armLColor?: string;
  armRColor?: string;
  legLColor?: string;
  legRColor?: string;
  equippedIds?: string[];
  animation?: PokoAnimation;
  yaw?: number;
  onYawChange?: (deg: number) => void;
  height?: number;
  interactive?: boolean;
  autoRotate?: boolean;
}

const MODEL_URL = '/models/pokodefault.glb';

export function PokoAvatar3D({
  headColor,
  torsoColor,
  armsColor,
  legsColor,
  armLColor,
  armRColor,
  legLColor,
  legRColor,
  equippedIds = [],
  animation = 'Poko_Idle',
  yaw,
  onYawChange,
  height = 480,
  interactive = true,
  autoRotate = false,
}: PokoAvatar3DProps) {
  const containerRef = useRef<HTMLDivElement | null>(null);
  const [status, setStatus] = useState<'loading' | 'ready' | 'error'>('loading');
  const [dragging, setDragging] = useState(false);

  const materialsRef = useRef<{
    head: THREE.MeshStandardMaterial | null;
    torso: THREE.MeshStandardMaterial | null;
    armL: THREE.MeshStandardMaterial | null;
    armR: THREE.MeshStandardMaterial | null;
    legL: THREE.MeshStandardMaterial | null;
    legR: THREE.MeshStandardMaterial | null;
  }>({
    head: null,
    torso: null,
    armL: null,
    armR: null,
    legL: null,
    legR: null,
  });

  const mixerRef = useRef<THREE.AnimationMixer | null>(null);
  const actionsRef = useRef<Map<string, THREE.AnimationAction>>(new Map());
  const activeActionRef = useRef<THREE.AnimationAction | null>(null);

  const orbitRef = useRef({
    yawRad: ((yaw ?? 18) * Math.PI) / 180,
    pitchRad: 0.1,
    distance: 4.5,
    centerY: 1.0,
    isDragging: false,
    lastX: 0,
    lastY: 0,
    autoRotate,
  });

  useEffect(() => {
    orbitRef.current.autoRotate = autoRotate;
  }, [autoRotate]);

  useEffect(() => {
    if (typeof yaw === 'number' && !orbitRef.current.isDragging) {
      orbitRef.current.yawRad = (yaw * Math.PI) / 180;
    }
  }, [yaw]);

  // Live color updates directly on the real GLB mesh materials
  useEffect(() => {
    const mats = materialsRef.current;
    const hasHoodie = equippedIds.includes('studio-hoodie');
    const apply = (mat: THREE.MeshStandardMaterial | null, hex: string) => {
      if (mat) {
        mat.color.set(hex);
        mat.needsUpdate = true;
      }
    };
    apply(mats.head, headColor);
    apply(mats.torso, hasHoodie ? '#2563eb' : torsoColor);
    apply(mats.armL, hasHoodie ? '#1d4ed8' : (armLColor ?? armsColor));
    apply(mats.armR, hasHoodie ? '#1d4ed8' : (armRColor ?? armsColor));
    apply(mats.legL, legLColor ?? legsColor);
    apply(mats.legR, legRColor ?? legsColor);
  }, [headColor, torsoColor, armsColor, legsColor, armLColor, armRColor, legLColor, legRColor, equippedIds]);

  // Smooth animation crossfading between built-in GLB clips
  useEffect(() => {
    const actions = actionsRef.current;
    const nextAction = actions.get(animation) ?? actions.get('Poko_Idle');
    if (!nextAction || nextAction === activeActionRef.current) return;

    const prev = activeActionRef.current;
    nextAction.reset().fadeIn(0.22).play();
    if (prev) {
      prev.fadeOut(0.22);
    }
    activeActionRef.current = nextAction;
  }, [animation]);

  useEffect(() => {
    const container = containerRef.current;
    if (!container) return;

    let disposed = false;
    let renderer: THREE.WebGLRenderer;
    try {
      renderer = new THREE.WebGLRenderer({
        antialias: true,
        alpha: true,
        powerPreference: 'high-performance',
      });
    } catch {
      setStatus('error');
      return;
    }

    const width = Math.max(container.clientWidth, 160);
    const renderHeight = Math.max(container.clientHeight || height, 180);
    renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
    renderer.setSize(width, renderHeight);
    renderer.outputColorSpace = THREE.SRGBColorSpace;
    renderer.toneMapping = THREE.ACESFilmicToneMapping;
    renderer.toneMappingExposure = 1.1;
    renderer.shadowMap.enabled = true;
    renderer.shadowMap.type = THREE.PCFShadowMap;
    container.innerHTML = '';
    container.appendChild(renderer.domElement);

    const scene = new THREE.Scene();
    const camera = new THREE.PerspectiveCamera(34, width / renderHeight, 0.05, 100);

    // Even, color-accurate studio lighting so limbs keep identical color during all animations
    const hemi = new THREE.HemisphereLight('#ffffff', '#cbd5e1', 1.55);
    scene.add(hemi);

    const keyLight = new THREE.DirectionalLight('#ffffff', 0.85);
    keyLight.position.set(3.5, 6, 5);
    keyLight.castShadow = true;
    keyLight.shadow.mapSize.set(1024, 1024);
    keyLight.shadow.camera.near = 0.5;
    keyLight.shadow.camera.far = 20;
    keyLight.shadow.bias = -0.0005;
    scene.add(keyLight);

    const backFill = new THREE.DirectionalLight('#f1f5f9', 0.55);
    backFill.position.set(-3.5, 4, -4.5);
    scene.add(backFill);

    const sideFill = new THREE.DirectionalLight('#f8fafc', 0.45);
    sideFill.position.set(-4, 2.5, 3);
    scene.add(sideFill);

    // Studio floor pedestal
    const pedestalGroup = new THREE.Group();
    scene.add(pedestalGroup);

    const floorMesh = new THREE.Mesh(
      new THREE.CylinderGeometry(1.1, 1.2, 0.08, 48),
      new THREE.MeshStandardMaterial({ color: '#1b1d24', roughness: 0.85, metalness: 0.08 }),
    );
    floorMesh.position.y = -0.04;
    floorMesh.receiveShadow = true;
    pedestalGroup.add(floorMesh);

    const ringMesh = new THREE.Mesh(
      new THREE.RingGeometry(1.0, 1.08, 48),
      new THREE.MeshBasicMaterial({
        color: '#335fff',
        transparent: true,
        opacity: 0.25,
        side: THREE.DoubleSide,
      }),
    );
    ringMesh.rotation.x = -Math.PI / 2;
    ringMesh.position.y = 0.003;
    pedestalGroup.add(ringMesh);

    const loader = new GLTFLoader();
    loader.load(
      MODEL_URL,
      (gltf) => {
        if (disposed) return;

        const root = gltf.scene;
        const hasSplitParts = Boolean(
          root.getObjectByName('Poko_Head') || root.getObjectByName('Poko_Torso'),
        );

        const cloneColorableMat = (mesh: THREE.Mesh, colorHex: string): THREE.MeshStandardMaterial => {
          const mat = new THREE.MeshStandardMaterial({
            color: new THREE.Color(colorHex),
            roughness: 0.52,
            metalness: 0.02,
          });
          mat.needsUpdate = true;
          mesh.material = mat;
          return mat;
        };

        const hasHoodie = equippedIds.includes('studio-hoodie');

        root.traverse((obj) => {
          if (!(obj instanceof THREE.Mesh)) return;
          const name = obj.name || '';
          const parentName = obj.parent?.name || '';
          const key = `${name} ${parentName}`;

          // Hide combined Poko_Body so independent colored parts render cleanly without z-fighting
          if (hasSplitParts && (name === 'Poko_Body' || name === 'Poko_Body_mesh' || parentName === 'Poko_Body')) {
            obj.visible = false;
            return;
          }

          if (/Poko_Face/i.test(key)) {
            // Keep the face handler plane fully invisible except for the face decal texture
            obj.castShadow = false;
            obj.receiveShadow = false;
            obj.renderOrder = 2;
            const mat = obj.material;
            if (mat instanceof THREE.MeshStandardMaterial) {
              mat.transparent = true;
              mat.alphaTest = 0.05;
              mat.depthWrite = false;
              mat.roughness = 0.55;
              mat.metalness = 0;
              mat.side = THREE.FrontSide;
              mat.needsUpdate = true;
            }
            return;
          }

          obj.castShadow = true;
          obj.receiveShadow = true;

          if (/Poko_Head/i.test(key)) {
            materialsRef.current.head = cloneColorableMat(obj, headColor);
          } else if (/Poko_Torso/i.test(key)) {
            materialsRef.current.torso = cloneColorableMat(obj, hasHoodie ? '#2563eb' : torsoColor);
          } else if (/Poko_ArmL/i.test(key)) {
            materialsRef.current.armL = cloneColorableMat(obj, hasHoodie ? '#1d4ed8' : (armLColor ?? armsColor));
          } else if (/Poko_ArmR/i.test(key)) {
            materialsRef.current.armR = cloneColorableMat(obj, hasHoodie ? '#1d4ed8' : (armRColor ?? armsColor));
          } else if (/Poko_LegL/i.test(key)) {
            materialsRef.current.legL = cloneColorableMat(obj, legLColor ?? legsColor);
          } else if (/Poko_LegR/i.test(key)) {
            materialsRef.current.legR = cloneColorableMat(obj, legRColor ?? legsColor);
          }
        });

        // Ground the model on y = 0 and compute ideal camera distance automatically
        const box = new THREE.Box3().setFromObject(root);
        const size = new THREE.Vector3();
        const center = new THREE.Vector3();
        box.getSize(size);
        box.getCenter(center);

        root.position.x -= center.x;
        root.position.z -= center.z;
        root.position.y -= box.min.y;
        scene.add(root);

        const maxDim = Math.max(size.y, size.x, 1);
        orbitRef.current.centerY = size.y * 0.52;
        // Give enough headroom for raised arms (e.g. Poko_Wave) on all aspect ratios.
        orbitRef.current.distance = maxDim * 2.7;

        // Scale pedestal proportionally to character footprint
        const pedScale = Math.max(0.4, Math.min(2.5, size.x * 0.72));
        pedestalGroup.scale.set(pedScale, 1, pedScale);

        keyLight.shadow.camera.left = -size.y * 1.2;
        keyLight.shadow.camera.right = size.y * 1.2;
        keyLight.shadow.camera.top = size.y * 1.6;
        keyLight.shadow.camera.bottom = -size.y * 0.5;

        // Wire up built-in animations (Poko_Idle, Poko_Wave, Poko_Walk, Poko_Run)
        if (gltf.animations && gltf.animations.length > 0) {
          const mixer = new THREE.AnimationMixer(root);
          mixerRef.current = mixer;
          const map = new Map<string, THREE.AnimationAction>();
          for (const clip of gltf.animations) {
            map.set(clip.name, mixer.clipAction(clip));
          }
          actionsRef.current = map;
          const initial = map.get(animation) ?? map.get('Poko_Idle') ?? mixer.clipAction(gltf.animations[0]);
          initial.play();
          activeActionRef.current = initial;
        }

        setStatus('ready');
      },
      undefined,
      () => {
        if (!disposed) {
          setStatus('error');
        }
      },
    );

    const resizeObserver = new ResizeObserver((entries) => {
      for (const entry of entries) {
        const w = Math.max(entry.contentRect.width, 160);
        const h = Math.max(entry.contentRect.height, 180);
        camera.aspect = w / h;
        camera.updateProjectionMatrix();
        renderer.setSize(w, h);
      }
    });
    resizeObserver.observe(container);

    let rafId = 0;
    let lastTime = performance.now();
    const lookTarget = new THREE.Vector3();

    const animate = (now: number) => {
      rafId = requestAnimationFrame(animate);
      if (document.hidden) {
        lastTime = now;
        return;
      }
      const delta = Math.min(Math.max((now - lastTime) / 1000, 0), 0.05);
      lastTime = now;

      if (mixerRef.current) {
        mixerRef.current.update(delta);
      }

      if (orbitRef.current.autoRotate && !orbitRef.current.isDragging) {
        orbitRef.current.yawRad += 0.008;
      }

      const { yawRad, pitchRad, distance, centerY } = orbitRef.current;
      const clampedPitch = Math.max(-0.22, Math.min(0.65, pitchRad));
      lookTarget.set(0, centerY, 0);
      camera.position.set(
        Math.sin(yawRad) * Math.cos(clampedPitch) * distance,
        centerY + Math.sin(clampedPitch) * distance,
        Math.cos(yawRad) * Math.cos(clampedPitch) * distance,
      );
      camera.lookAt(lookTarget);

      renderer.render(scene, camera);
    };

    rafId = requestAnimationFrame(animate);

    return () => {
      disposed = true;
      cancelAnimationFrame(rafId);
      resizeObserver.disconnect();
      if (mixerRef.current) {
        mixerRef.current.stopAllAction();
        mixerRef.current = null;
      }
      actionsRef.current.clear();
      activeActionRef.current = null;
      materialsRef.current = { head: null, torso: null, armL: null, armR: null, legL: null, legR: null };
      renderer.dispose();
    };
    // Build scene and load GLB once; colors and animations update via dedicated effects
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  function handlePointerDown(e: React.PointerEvent<HTMLDivElement>) {
    if (!interactive) return;
    orbitRef.current.isDragging = true;
    orbitRef.current.lastX = e.clientX;
    orbitRef.current.lastY = e.clientY;
    setDragging(true);
    e.currentTarget.setPointerCapture(e.pointerId);
  }

  function handlePointerMove(e: React.PointerEvent<HTMLDivElement>) {
    if (!interactive || !orbitRef.current.isDragging) return;
    const dx = e.clientX - orbitRef.current.lastX;
    const dy = e.clientY - orbitRef.current.lastY;
    orbitRef.current.lastX = e.clientX;
    orbitRef.current.lastY = e.clientY;
    orbitRef.current.yawRad -= dx * 0.011;
    orbitRef.current.pitchRad = Math.max(-0.22, Math.min(0.65, orbitRef.current.pitchRad + dy * 0.008));

    if (onYawChange) {
      const deg = ((orbitRef.current.yawRad * 180) / Math.PI) % 360;
      const normalized = Math.round(deg > 180 ? deg - 360 : deg < -180 ? deg + 360 : deg);
      onYawChange(normalized);
    }
  }

  function handlePointerUp(e: React.PointerEvent<HTMLDivElement>) {
    if (!orbitRef.current.isDragging) return;
    orbitRef.current.isDragging = false;
    setDragging(false);
    try {
      e.currentTarget.releasePointerCapture(e.pointerId);
    } catch {
      // ignore
    }
  }

  function handleWheel(e: React.WheelEvent<HTMLDivElement>) {
    if (!interactive) return;
    e.preventDefault();
    orbitRef.current.distance = Math.max(2.0, Math.min(18.0, orbitRef.current.distance + e.deltaY * 0.006));
  }

  if (status === 'error') {
    return (
      <div style={{ display: 'flex', flexDirection: 'column', alignItems: 'center', justifyContent: 'center', height }}>
        <PokoAvatarPreview
          headColor={headColor}
          torsoColor={torsoColor}
          armsColor={armsColor}
          legsColor={legsColor}
          equippedIds={equippedIds}
          rotation={yaw ?? 0}
          mode="3D"
          size={Math.min(height - 40, 280)}
        />
      </div>
    );
  }

  return (
    <div
      style={{
        position: 'relative',
        width: '100%',
        height,
        cursor: interactive ? (dragging ? 'grabbing' : 'grab') : 'default',
        touchAction: 'none',
        userSelect: 'none',
      }}
      onPointerDown={handlePointerDown}
      onPointerMove={handlePointerMove}
      onPointerUp={handlePointerUp}
      onPointerCancel={handlePointerUp}
      onWheel={handleWheel}
    >
      <div ref={containerRef} style={{ width: '100%', height: '100%' }} />

      {status === 'loading' && (
        <div
          style={{
            position: 'absolute',
            inset: 0,
            display: 'flex',
            flexDirection: 'column',
            alignItems: 'center',
            justifyContent: 'center',
            gap: '0.65rem',
            background: 'var(--poko-surface)',
            color: 'var(--poko-text-muted)',
            fontSize: '0.875rem',
            fontWeight: 600,
          }}
        >
          <span
            aria-hidden="true"
            style={{
              width: 26,
              height: 26,
              borderRadius: '50%',
              border: '2.5px solid var(--poko-border)',
              borderTopColor: 'var(--poko-blue)',
              animation: 'poko-spin 0.8s linear infinite',
            }}
          />
          <span>Loading Poko character…</span>
        </div>
      )}
    </div>
  );
}
