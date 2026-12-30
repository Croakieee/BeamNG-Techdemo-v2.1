vec4 prepassValue(vec3 world, vec3 normal)
{
    float depth = dot(world - frame.eyeAndTime.xyz, frame.cameraForward.xyz) / frame.screen.w;
    vec3 local = vec3(dot(normal, frame.cameraRight.xyz), dot(normal, frame.cameraForward.xyz), dot(normal, frame.cameraUp.xyz));
    return vec4(normalize(local), depth);
}
