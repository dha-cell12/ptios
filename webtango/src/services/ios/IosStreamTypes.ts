export const IOS_STREAM_PROFILES = ['fast', 'rtc', 'worker', 'eco'] as const;

export type IosStreamProfile = typeof IOS_STREAM_PROFILES[number];

export type IosStreamUI = {
  canvas: HTMLCanvasElement;
  workerCanvas: HTMLCanvasElement;
  video: HTMLVideoElement;
  latencyOverlay: HTMLElement;
};
